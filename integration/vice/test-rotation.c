#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint64_t CLOCK;
enum { NUM_DISK_UNITS = 2, BRA_BYTE_READY = 2 };
typedef struct {
  unsigned mynumber;
  CLOCK *clk_ptr;
} unit_t;
typedef struct {
  unit_t *diskunit;
  int req_ref_cycles, rpm, wobble_factor, read_write_mode;
  int GCR_image_loaded, GCR_dirty_track, complicated_image_loaded;
  unsigned GCR_current_track_size, GCR_head_offset;
  uint8_t *GCR_track_start_ptr, GCR_read, GCR_write_value;
  int byte_ready_active;
  unsigned byte_ready_edge, byte_ready_level;
} drive_t;

#include "rotation.inc"
#define rotation_1541_simple reference
#include "reference.inc"
#undef rotation_1541_simple
#include "patched.inc"

static void compare(int frequency, int zone, int rpm, int wobble, int media,
                    unsigned accum) {
  CLOCK clk = UINT32_MAX;
  unit_t units[] = {{0, &clk}, {1, &clk}};
  uint8_t tracks[2][6] = {{0xff, 0xff, 0x25, 0, 0x5a, 0xc3}};
  memcpy(tracks[1], tracks[0], sizeof tracks[0]);
  drive_t drives[2] = {0};
  for (int i = 0; i < 2; i++) {
    rotation[i] = (rotation_t){.frequency = frequency,
                               .speed_zone = zone,
                               .rotation_last_clk = clk,
                               .accum = accum,
                               .bit_counter = 7,
                               .last_write_data = 0xa5,
                               .last_read_data = 0x13c};
    drives[i].diskunit = &units[i];
    drives[i].rpm = rpm;
    drives[i].wobble_factor = wobble;
    drives[i].GCR_image_loaded = media != 0;
    drives[i].GCR_track_start_ptr = media == 1 ? NULL : tracks[i];
    drives[i].GCR_current_track_size = sizeof tracks[i];
    drives[i].GCR_head_offset = sizeof tracks[i] * 8 - 1;
    drives[i].GCR_write_value = 0x96;
  }

  const unsigned steps[] = {0, 1, 2, 3, 4, 8, 31, 999, 1000, 1001, 40000};
  for (int reading = 1; reading >= 0; reading--) {
    for (unsigned j = 0; j < sizeof steps / sizeof *steps; j++) {
      clk += steps[j];
      for (int i = 0; i < 2; i++) {
        drives[i].read_write_mode = reading;
        drives[i].req_ref_cycles = 1;
        drives[i].byte_ready_active = j % 2 ? BRA_BYTE_READY : 0;
        drives[i].byte_ready_edge = drives[i].byte_ready_level = 0;
      }
      reference(&drives[0]);
      rotation_1541_simple(&drives[1]);
#define CHECK(a, field) assert(a[0].field == a[1].field)
      CHECK(rotation, accum);
      CHECK(rotation, rotation_last_clk);
      CHECK(rotation, bit_counter);
      CHECK(rotation, last_read_data);
      CHECK(rotation, last_write_data);
      CHECK(drives, req_ref_cycles);
      CHECK(drives, GCR_head_offset);
      CHECK(drives, GCR_read);
      CHECK(drives, GCR_dirty_track);
      CHECK(drives, complicated_image_loaded);
      CHECK(drives, byte_ready_edge);
      CHECK(drives, byte_ready_level);
#undef CHECK
      assert(memcmp(tracks[0], tracks[1], sizeof tracks[0]) == 0);
    }
  }
}

int main(void) {
  for (int freq = 0; freq < 2; freq++) {
    for (int zone = 0; zone < 4; zone++) {
      unsigned boundary = 1000000 - rot_speed_bps[freq][zone];
      for (int media = 0; media < 3; media++) {
        compare(freq, zone, 30000, 0, media, 0);
        compare(freq, zone, 30000, 0, media, boundary - 1);
        compare(freq, zone, 30000, 0, media, boundary);
        compare(freq, zone, 30000, 0, media, 999999);
        compare(freq, zone, 30000, -32, media, boundary);
        compare(freq, zone, 32000, 0, media, boundary);
        compare(freq, zone, 28000, 32, media, boundary);
      }
    }
  }
  puts("Rotation state, byte-ready signals and disk writes matched");
}
