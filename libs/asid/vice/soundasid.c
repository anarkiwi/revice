/*
 * soundasid.c - VICE adapter: ASID-over-MIDI sound device.
 *
 * The protocol codec (SID register tracking + SysEx update encoding) lives in
 * the revice asid core (libs/asid) and is unit-tested there. This file is the
 * VICE/ALSA half: it enumerates and opens a MIDI port, drives the encoded
 * messages onto it, registers the VICE sound_device_t, and translates the
 * emulator's per-write dump callback (with IRQ-relative timing) into core
 * calls.
 *
 * Example usage:
 *
 *    x64 -sounddev asid -soundarg 1
 *
 * Originally written by aTc <aTc@k-n-p.org>, updated by josh@vandervecken.com.
 *
 * This file is part of VICE, the Versatile Commodore Emulator.
 * See README for copyright notice.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#include "debug.h"
#include "log.h"
#include "vice.h"

#include "interrupt.h"
#include "machine.h"
#include "maincpu.h"

#include "sound.h"
#include "types.h"

#include "revice_asid.h"

#include <alsa/asoundlib.h>

#include <errno.h>
#include <stdlib.h>

static snd_seq_t *seq;
static int vport, queue_id;

static asid_core_t asid;
static uint32_t bytes_total = 0;

/* Per-chip realtime flush timing (emulator IRQ clock + host wall clock). */
static struct {
  CLOCK last_irq;
  CLOCK first_irq;
  uint64_t start_clock;
} asid_timing[ASID_CHIPS];

static uint64_t get_clock(void) {
  struct timespec res;
  clock_gettime(CLOCK_MONOTONIC, &res);
  return ((uint64_t)res.tv_sec * 1000000000u) + res.tv_nsec;
}

static int _send_message(const uint8_t *message, uint8_t message_len,
                         uint64_t nsec);

/* TODO: refactor libmididrv API for cross platform support. */
static int _initialize_midi(void) {
  int result =
      snd_seq_open(&seq, "default", SND_SEQ_OPEN_OUTPUT, SND_SEQ_NONBLOCK);
  if (result < 0) {
    log_message(LOG_DEFAULT, "snd_seq_open() failed");
    return -1;
  }

  snd_seq_set_client_name(seq, "asid");

  snd_seq_set_client_pool_output(seq, 65536);
  return 0;
}

static int _open_port(int port_number) {
  const unsigned int caps =
      SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE;
  snd_seq_client_info_t *cinfo;
  snd_seq_port_info_t *pinfo;
  snd_seq_port_subscribe_t *subscription;
  snd_seq_addr_t sender, receiver = {0};
  int count = 0;
  snd_seq_client_info_alloca(&cinfo);
  snd_seq_port_info_alloca(&pinfo);
  snd_seq_client_info_set_client(cinfo, -1);
  while (snd_seq_query_next_client(seq, cinfo) >= 0) {
    int client = snd_seq_client_info_get_client(cinfo);
    if (!client) {
      continue;
    }
    snd_seq_port_info_set_client(pinfo, client);
    snd_seq_port_info_set_port(pinfo, -1);
    while (snd_seq_query_next_port(seq, pinfo) >= 0) {
      int port = snd_seq_port_info_get_port(pinfo);
      if (!(snd_seq_port_info_get_type(pinfo) &
            SND_SEQ_PORT_TYPE_MIDI_GENERIC) ||
          (snd_seq_port_info_get_capability(pinfo) & caps) != caps) {
        continue;
      }
      log_message(LOG_DEFAULT, "Port %d : %s:%d", count,
                  snd_seq_client_info_get_name(cinfo), port);
      if (count == port_number) {
        receiver.client = client;
        receiver.port = port;
      }
      ++count;
    }
  }
  if (port_number < 0 || port_number >= count) {
    log_message(LOG_DEFAULT, "Select a MIDI port with -soundarg <n>");
    return -1;
  }

  sender.client = snd_seq_client_id(seq);
  vport = snd_seq_create_simple_port(
      seq, "asid", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
      SND_SEQ_PORT_TYPE_MIDI_GENERIC);

  if (vport < 0) {
    return -1;
  }

  sender.port = vport;
  snd_seq_port_subscribe_alloca(&subscription);
  snd_seq_port_subscribe_set_sender(subscription, &sender);
  snd_seq_port_subscribe_set_dest(subscription, &receiver);
  snd_seq_port_subscribe_set_time_update(subscription, 1);
  snd_seq_port_subscribe_set_time_real(subscription, 1);

  if (snd_seq_subscribe_port(seq, subscription)) {
    return -1;
  }

  queue_id = snd_seq_alloc_queue(seq);
  if (queue_id < 0 || snd_seq_start_queue(seq, queue_id, NULL) < 0 ||
      snd_seq_drain_output(seq) < 0) {
    return -1;
  }

  if (_send_message(asid_core_start_msg, sizeof(asid_core_start_msg), 0)) {
    log_message(LOG_DEFAULT, "asid start failed");
    return -1;
  }

  memset(asid_timing, 0, sizeof(asid_timing));
  return 0;
}

static int _send_message(const uint8_t *message, uint8_t message_len,
                         uint64_t nsec) {
  snd_seq_event_t ev;
  snd_seq_ev_clear(&ev);
  snd_seq_ev_set_source(&ev, vport);
  snd_seq_ev_set_subs(&ev);
  snd_seq_ev_set_sysex(&ev, message_len, (void *)message);
  if (nsec) {
    snd_seq_real_time_t time;
    time.tv_sec = nsec / 1000000000u;
    time.tv_nsec = nsec % 1000000000u;
    snd_seq_ev_schedule_real(&ev, queue_id, SND_SEQ_TIME_MODE_REL, &time);
  } else {
    snd_seq_ev_set_direct(&ev);
  }
  if (snd_seq_event_output_direct(seq, &ev) < 0) {
    log_message(LOG_DEFAULT, "snd_seq_event_output_direct() failed");
    return -1;
  }

  bytes_total += message_len;
  return 0;
}

/* Core emit callback: push an encoded SysEx message onto the MIDI queue. */
static void asid_emit(void *ctx, uint8_t chip, const uint8_t *msg, size_t len,
                      uint64_t nsec) {
  (void)ctx;
  (void)chip;
  _send_message(msg, (uint8_t)len, nsec);
}

static int asid_init(const char *param, int *speed, int *fragsize, int *fragnr,
                     int *channels) {
  char *end;
  long arg;
  if (!param || !*param) {
    param = "0";
  }
  errno = 0;
  arg = strtol(param, &end, 10);
  if (errno || *end || arg < 0 || arg > 2047) {
    log_message(LOG_DEFAULT, "Invalid ASID -soundarg");
    return -1;
  }

  *channels = 2;
  if (_initialize_midi()) {
    return -1;
  }
  bytes_total = 0;
  asid_core_init(&asid, arg & 1024);
  if (_open_port(arg & 1023)) {
    log_message(LOG_DEFAULT, "Open port failed");
    snd_seq_close(seq);
    seq = NULL;
    return -1;
  }
  return 0;
}

static void asid_flush_irq(uint8_t chipno) {
  CLOCK irq_clk = maincpu_int_status->irq_clk;

  if (asid_should_flush_on_irq(irq_clk, asid_timing[chipno].last_irq)) {
    uint64_t now = get_clock();
    int64_t n;
    if (!asid_timing[chipno].start_clock ||
        irq_clk < asid_timing[chipno].last_irq) {
      asid_timing[chipno].first_irq = irq_clk;
      asid_timing[chipno].start_clock = now;
    }
    asid_timing[chipno].last_irq = irq_clk;
    n = (int64_t)asid_clock_to_nanos(
            irq_clk - asid_timing[chipno].first_irq + ASID_CYCLE_PAD,
            (uint64_t)machine_get_cycles_per_second()) -
        (int64_t)(now - asid_timing[chipno].start_clock);
    if (n < 0) {
      float slip_ms = labs(n) / 1e6;
      if (slip_ms > 1) {
        log_message(LOG_DEFAULT, "asid slip by %fms", slip_ms);
      }
      n = 0;
    }
    asid_core_flush(&asid, chipno, (uint64_t)n, asid_emit, NULL);
  }
}

static int asid_dump2(CLOCK clks, CLOCK irq_clks, CLOCK nmi_clks,
                      uint8_t chipno, uint16_t addr, uint8_t byte) {
  uint8_t reg = addr & 0x1f;
  if (chipno >= ASID_CHIPS) {
    return 0;
  }
  asid_flush_irq(chipno);
  if (reg > ASID_MAX_SID_REG) {
    return 0;
  }

  asid_core_set_reg(&asid, chipno, reg, byte, asid_emit, NULL);
  return 0;
}

static int asid_write(int16_t *pbuf, size_t nr) {
  /* A completed IRQ can have no subsequent SID writes. */
  for (uint8_t chip = 0; chip < ASID_CHIPS; ++chip) {
    if (asid.chip[chip].dirty_count) {
      asid_flush_irq(chip);
    }
  }
  return 0;
}

static void asid_close(void) {
  if (seq) {
    snd_seq_free_queue(seq, queue_id);
    _send_message(asid_core_stop_msg, sizeof(asid_core_stop_msg), 0);
    log_message(LOG_DEFAULT, "%u asid bytes sent, %u bytes saved", bytes_total,
                asid.bytes_saved);
    snd_seq_close(seq);
    seq = NULL;
  }
}

static sound_device_t asid_device = {
    .name = "asid",
    .init = asid_init,
    .write = asid_write,
    .dump2 = asid_dump2,
    .close = asid_close,
    .max_channels = 2,
};

int sound_init_asid_device(void) { return sound_register_device(&asid_device); }
