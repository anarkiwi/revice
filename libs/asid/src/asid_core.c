/*
 * asid_core.c - ASID-over-MIDI protocol codec. See revice_asid.h.
 *
 * This file is part of VICE, the Versatile Commodore Emulator.
 * See LICENSE for copyright notice (GPL-2.0-or-later).
 */

#include "revice_asid.h"

#include <string.h>

const uint8_t asid_core_start_msg[4] = {ASID_SYSEX_START, ASID_SYSEX_MAN_ID,
                                        ASID_CMD_START, ASID_SYSEX_STOP};
const uint8_t asid_core_stop_msg[4] = {ASID_SYSEX_START, ASID_SYSEX_MAN_ID,
                                       ASID_CMD_STOP, ASID_SYSEX_STOP};

static const uint8_t asid_prefix[2] = {ASID_SYSEX_START, ASID_SYSEX_MAN_ID};
static const uint8_t asid_update[ASID_CHIPS] = {ASID_CMD_UPDATE,
                                                ASID_CMD_UPDATE2};
static const uint8_t asid_update_reg[ASID_CHIPS] = {ASID_CMD_UPDATE_REG,
                                                    ASID_CMD_UPDATE2_REG};

/* Order in which registers are packed into the standard update payload.
   IDs 25-27 are not implemented (rumoured re-writes of 4/11/18). */
static const uint8_t regmap[ASID_NUM_REGS] = {
    0,  1,  2,  3,  5,  6,  7,  8,  9,  10, 12, 13, 14,
    15, 16, 17, 19, 20, 21, 22, 23, 24, 4,  11, 18};

/* Writable-bit mask per SID register. */
static const uint8_t regmask[ASID_NUM_REGS] = {
    /* 0    1    2    3    4    5    6    7  */
    255, 255, 255, 15, 255, 255, 255, 255,
    /* 8    9   10   11   12   13   14   15  */
    255, 255, 15, 255, 255, 255, 255, 255,
    /* 16  17   18   19   20   21   22   23  24 */
    255, 15, 255, 255, 255, 7, 255, 255, 255};

void asid_core_init(asid_core_t *core, int use_update_reg) {
  int chip;

  memset(core, 0, sizeof(*core));
  core->use_update_reg = use_update_reg ? 1 : 0;

  for (chip = 0; chip < ASID_CHIPS; ++chip) {
    asid_chip_t *state = &core->chip[chip];
    memcpy(state->update_buffer, asid_prefix, sizeof(asid_prefix));
    memcpy(state->update_reg_buffer, asid_prefix, sizeof(asid_prefix));
    state->update_buffer[sizeof(asid_prefix)] = asid_update[chip];
    state->update_reg_buffer[sizeof(asid_prefix)] = asid_update_reg[chip];
  }
}

void asid_core_flush(asid_core_t *core, uint8_t chip, uint64_t nsec,
                     asid_emit_fn emit, void *ctx) {
  asid_chip_t *state;
  uint8_t i;
  uint8_t *msg;
  size_t pos = sizeof(asid_prefix) + 1;
  int short_form;
  enum { HEADER_SIZE = 8 };
  uint32_t mask = 0;
  uint32_t msb = 0;

  if (chip >= ASID_CHIPS) {
    return;
  }
  state = &core->chip[chip];

  if (!state->dirty_count) {
    return;
  }

  /* Register pairs cost one extra byte per value but omit both masks. */
  short_form = core->use_update_reg && state->dirty_count < HEADER_SIZE;
  if (short_form) {
    msg = state->update_reg_buffer;
    core->bytes_saved += HEADER_SIZE - state->dirty_count;
  } else {
    msg = state->update_buffer;
    pos += HEADER_SIZE;
  }

  for (i = 0; i < ASID_NUM_REGS; ++i) {
    uint8_t reg = regmap[i];
    uint8_t val;
    if (!state->sid_modified[reg]) {
      continue;
    }
    val = state->sid_register[reg];
    if (short_form) {
      msg[pos++] = reg | ((val & 0x80) >> 1);
    } else {
      mask |= 1u << i;
      msb |= (uint32_t)(val >> 7) << i;
    }
    msg[pos++] = val & 0x7f;
  }
  if (!short_form) {
    uint8_t *header = msg + sizeof(asid_prefix) + 1;
    for (i = 0; i < HEADER_SIZE / 2; ++i) {
      header[i] = mask & 0x7f;
      header[i + HEADER_SIZE / 2] = msb & 0x7f;
      mask >>= 7;
      msb >>= 7;
    }
  }
  msg[pos++] = ASID_SYSEX_STOP;
  state->dirty_count = 0;
  memset(state->sid_modified, 0, sizeof(state->sid_modified));
  emit(ctx, chip, msg, pos, nsec);
}

void asid_core_set_reg(asid_core_t *core, uint8_t chip, uint8_t reg,
                       uint8_t byte, asid_emit_fn emit, void *ctx) {
  asid_chip_t *state;

  if (chip >= ASID_CHIPS || reg >= ASID_NUM_REGS) {
    return;
  }
  state = &core->chip[chip];

  byte = regmask[reg] & byte;
  if (state->sid_register[reg] == byte) {
    return;
  }
  /* Flush on change to a control register so its previous edge is sent. */
  if ((reg == 4 || reg == 11 || reg == 18) && state->sid_modified[reg]) {
    asid_core_flush(core, chip, 0, emit, ctx);
  }
  state->sid_register[reg] = byte;
  if (!state->sid_modified[reg]) {
    state->sid_modified[reg] = 1;
    ++state->dirty_count;
  }
}

uint64_t asid_clock_to_nanos(uint64_t clock, uint64_t cycles_per_sec) {
  if (cycles_per_sec == 0) {
    cycles_per_sec = ASID_PAL_CYCLES_PER_SEC;
  }
  return (uint64_t)((double)clock / (double)cycles_per_sec * 1e9);
}

int asid_should_flush_on_irq(uint64_t irq_clk, uint64_t last_irq) {
  return (irq_clk - last_irq) > ASID_IRQ_FLUSH_THRESHOLD;
}
