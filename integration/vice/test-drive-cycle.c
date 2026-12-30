#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
  NUM_DISK_UNITS = 4,
  DRIVE_IDLE_NO_IDLE = 0,
  DRIVE_IDLE_SKIP_CYCLES,
  DRIVE_IDLE_TRAP_IDLE,
  DRIVE_IDLE_FRAME_IDLE
};
typedef struct {
  unsigned slot;
} drive_t;
typedef struct {
  drive_t *drives[1];
  int enable, idling_method;
} diskunit_context_t;

static diskunit_context_t *diskunit_context[NUM_DISK_UNITS];
static unsigned maincpu_clk;
static char trace[2 * NUM_DISK_UNITS + 2];
static unsigned used;

static void drive_cpu_execute_in_step(unsigned clk) {
  assert(clk == maincpu_clk);
  trace[used++] = '*';
}

static void drive_cpu_execute_one(diskunit_context_t *unit, unsigned clk) {
  assert(clk == maincpu_clk);
  trace[used++] = 'A' + unit->drives[0]->slot;
}

static void rotation_rotate_disk(drive_t *drive) {
  trace[used++] = 'a' + drive->slot;
}

#define drive_cycle_hook reference_hook
#include "original.inc"
#undef drive_cycle_hook
#define vice_ptr_to_uint(p) ((unsigned)(uintptr_t)(p))
static int drive_rom_loaded;
static void driverom_initialize_traps(diskunit_context_t *unit) { (void)unit; }
#include "candidate.inc"

static unsigned dispatches;
#define drive_cycle_dispatch() (dispatches++, drive_cycle_dispatch())
#include "hook.inc"

int main(void) {
  drive_t drives[NUM_DISK_UNITS];
  diskunit_context_t units[NUM_DISK_UNITS];
  for (unsigned i = 0; i < NUM_DISK_UNITS; i++) {
    drives[i].slot = i;
    units[i].drives[0] = &drives[i];
    diskunit_context[i] = &units[i];
  }
  /* Each slot has an enable bit and two idle mode bits. */
  for (unsigned state = 0; state < (1u << (3 * NUM_DISK_UNITS)); state++) {
    for (unsigned i = 0; i < NUM_DISK_UNITS; i++) {
      unsigned bits = state >> (3 * i);
      units[i].enable = bits & 1;
      assert(set_drive_idling_method((bits >> 1) & 3, (void *)(uintptr_t)i) ==
             0);
    }
    for (int pass = 0; pass < 2; pass++) {
      maincpu_clk++;
      used = 0;
      reference_hook();
      char expected[sizeof trace];
      unsigned count = used;
      memcpy(expected, trace, count);
      used = 0;
      dispatches = 0;
      drive_cycle_hook();
      assert(dispatches == (pass == 0 || count != 0));
      assert(used == count && memcmp(expected, trace, used) == 0);
    }
  }
  puts("All four-slot drive configurations matched on rebuild and reuse");
}
