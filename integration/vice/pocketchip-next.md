# Next PocketCHIP VICE 3.11 experiments

## Default to a diskless session on PocketCHIP

For the common case of BASIC, cartridges and self-contained programs,
start without hardware-level drive 8 emulation. VICE keeps the drive
model configured. Make this a launcher choice local to PocketCHIP.
Keep explicit user settings and snapshot drive state authoritative.

```sh
pocketchip-x64 +drive8truedrive
pocketchip-x64 +drive8truedrive -autostartprgmode 1 -autostart standalone.prg
```

The plus disables hardware emulation. Mode 1 injects a PRG directly into
RAM. VICE 3.11 normally builds a temporary disk for PRG autostart. Only
use injection for programs that can start this way and need no later
disk loads. A file extension alone cannot establish this.

Offer a separate disk launch with `-drive8truedrive -drive8idle 0` for
disk images, programs that load additional files and timing-sensitive
software. Allow frame idle as an explicit option. For an in-session
switch, enable the drive before loading the disk and allow it to reset.
Avoid switching on the first IEC read or on a motor timeout. Software
can probe an empty drive, and a stopped motor can coexist with running
drive code. Enabling hardware emulation resets drive clocks.

### Measurements on the installed package

Use the shipping `pocketchip-vice` 3.11-2 launcher with PAL and sound
enabled, without Revice patches. For each workload run the
[pocketrechip benchmark](https://github.com/anarkiwi/pocketrechip/blob/main/tools/vice-bench.sh)
for 20 million cycles per launch, alternating hardware emulation on,
off, off, on. Use direct PRG injection in both scrolling variants with
the BASIC program `10 PRINT 123456789:GOTO 10`.

| Workload | Late updates skipped with drive 8 hardware on | Hardware off |
|---|---:|---:|
| BASIC prompt | 1,238 / 1,750 (70.7%) | 164 / 1,750 (9.4%) |
| Scrolling PRG | 929 / 1,500 (61.9%) | 178 / 1,500 (11.9%) |

All four exit screenshots showed the scrolling program. Each pair matched
within its mode. The two modes captured different points in the scroll.
This checks that the program ran without establishing cycle equivalence.

Count skips over complete 250-frame windows only. VICE resets its
measurement window on a sync reset. These counters do not measure
physical display refreshes.

### Diskless instruction loop

The [drive patch](patches/mon-input/drive-cycle.patch) checks the number
of enabled no-idle drives inline. Only zero skips the call. A negative
count triggers a rebuild after configuration changes, including snapshot
restoration. Serial bus catch-up stays independent so a frame-idle drive
still receives service. The integration test counts dispatch calls and
compares the resulting CPU and rotation events against upstream.

On PocketCHIP, four 30-million-cycle BASIC runs using
`-pal +drive8truedrive -warp` took 9.05 and 8.89 seconds with the
[previous patch](https://github.com/anarkiwi/revice/blob/649338f/integration/vice/patches/mon-input/drive-cycle.patch)
and 8.55 and 8.40 seconds with the inline guard, in ABBA order. That
is 5.8% more throughput in warp mode. Normal playback is speed limited.

## Disk workloads

Keep cached dispatch in the baseline when evaluating disk access.
The [SDL2 results](README.md#pocketchip-comparison) show more presentations
while a directory load still runs below real time.

## Where CPU time went

One PocketCHIP run used the 3.11-2 build recipe with the dispatch patch,
symbols retained and no SDL profiling. The launcher used PAL, FastSID,
44.1 kHz mono ALSA and the default drive idle mode. Load and list a newly
formatted D64 with these arguments on the board.

```sh
c1541 -format revice,01 d64 trial.d64
pocketchip-x64 -pal -8 trial.d64 -keybuf 'load"$",8\nlist\n' \
    -exitscreenshot result.png -limitcycles 12000000
```

Running the workload through pocketrechip's benchmark under
`perf record -e cpu-clock -F 197` yielded 80.71% PAL speed. The PNG
matched the earlier directory listing byte for byte. Sampling included
startup and the harness. These are flat sample shares across the run.

| Symbol | Share |
|---|---:|
| maincpu_mainloop | 16.66% |
| drivecpu_execute | 10.98% |
| rotation_rotate_disk | 8.26% |
| drive_cycle_hook | 5.74% |
| __udivmoddi4 | 2.62% |
| autostart_advance | 2.55% |
| sinf32 | 2.36% |
| render_32_1x1_04 | 1.82% |
| cpmcart_check_and_run_z80 | 1.73% |

Library samples can have several callers. Dropping from 15.09 seconds to
the 12.18-second PAL budget requires saving about 19% of elapsed time.
The sample shares alone cannot predict that saving.

## Immediate option for ordinary disk access

Try `pocketchip-x64 -drive8idle 3`. In this
[frame-idle mode](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/doc/vice.texi#L6896-L6922)
VICE runs the drive on serial bus accesses and at frame boundaries.
The default runs it alongside the main CPU after every instruction.

Four runs of the directory test without perf used the same patched binary
in order 0, 3, 3, 0. Each ran for 12 million cycles with audio enabled.

| Drive 8 mode | Elapsed seconds | Overall PAL speed | Mean PAL speed |
|---|---:|---:|---:|
| 0, no idle | 15.08, 15.06 | 80.77%, 80.87% | 80.82% |
| 3, frame idle | 12.36, 12.53 | 98.54%, 97.20% | 97.87% |

All four directory screenshots matched byte for byte. Keep this optional.
The test covers one empty D64. Use `-drive8idle 0` for timing-sensitive
loaders and multi-drive setups pending compatibility testing.

## Proposed patches in test order

1. **Remove redundant division in [simple 1541 rotation](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/src/drive/rotation.c#L989-L1019).**
   The ARM build calls software division helpers. At the default 300 RPM
   the scale calculation multiplies and divides by 30000. Use the integer
   scale before those operations, retaining the exact wobble adjustment.
   Keep the general calculation for other speeds. After advancing the bit
   accumulator, handle zero crossings with a comparison and one crossing
   with a subtraction. Use the existing quotient and remainder for longer
   advances. Preserve the read and write side effects even if no bits moved.
   Compare head position, accumulator, shift registers, byte-ready edges
   and disk writes at every step across speed zones and snapshot restores.
2. **Reduce [drive CPU scheduling](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/src/drive/drivecpu.c#L394-L433) overhead.**
   Split clock advancement from the large instruction loop. For the
   no-idle 1541, update the fractional accumulator, stop clock and last
   clock even when the drive has already reached the new target. Enter
   the interpreter only if instructions are due. Preserve the existing
   last-clock write after execution on that path. Keep rotation and IEC
   ordering unchanged. Compare drive instruction and bus traces through
   reset, clock catch-up and two-drive transfers. Check ARM assembly for
   extra register saves on the common path.
3. **Inline inactive checks in the C64 instruction loop.**
   First test link-time optimization and inspect the generated ARM code.
   Look for calls to [CP/M dispatch](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/src/c64/cart/cpmcart.c#L282-L287)
   when the Z80 is stopped and [autostart](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/src/autostart.c#L1632-L1659)
   when idle. Preserve the reset-delay bookkeeping and test cartridge
   activation, snapshot restore and autostart cancellation.

Alternate baseline and candidate in ABBA order with the same profiling
options. Include BASIC, scrolling, a disk read and a write to a disposable
image. Compare PAL speed, SDL presentations, CPU time and ALSA underruns.
Reject changes that alter the reference traces or disk contents.
