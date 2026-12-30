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

## PocketCHIP 3.11-3 CPU trials

Build with GCC `-flto=auto` in both CFLAGS and CXXFLAGS and link x64
through the compiler driver. Keep the Cortex-A8 floating point options
and the drive dispatch patch. The ARM disassembly of `maincpu_mainloop`
shows the Z80 and autostart checks inlined. This keeps the existing
reset-delay handling, cartridge state and snapshot paths.

On an idle PocketCHIP with the ondemand governor, run 40 million PAL
cycles at the BASIC prompt with `-warp`. Run the stock build, an
experimental build with explicit inline guards for inactive CP/M and
autostart, then the LTO build. Repeat in reverse order.

| Build | Elapsed seconds | Throughput relative to stock |
|---|---:|---:|
| 3.11-3 | 11.32, 11.19 | 1.00 |
| Explicit guards | 10.15, 10.35 | 1.10 |
| LTO | 9.78, 9.78 | 1.15 |

Use LTO alone for these checks. At normal speed, scrolling BASIC with
sound enabled took 20.39 and 20.40 seconds per build for 20 million
cycles in ABBA order. Late updates skipped were 10 of 2,000 for stock
and 8 of 2,000 for LTO. This small difference does not establish an
improvement in display cadence. Exit screenshots matched across builds
within each workload.

## Simple 1541 rotation

The [rotation patch](patches/mon-input/rotation.patch) preserves the
wobble adjustment and cancels the RPM scale at the default 300 RPM.
A comparison handles no bit crossings. One subtraction handles the
first crossing, leaving quotient and remainder for longer advances.
The read and write paths still run when no bits move.

Run `test-pocketchip.sh` from a clean VICE 3.11 source root. It compares
the upstream and patched rotation functions after each step, including
head position, byte-ready signals, shift registers and track contents.
It covers both drive clocks, all four speed zones, different RPMs,
wobble, missing tracks and advances across the cycle chunk boundary.

Repeat the 12-million-cycle D64 directory workload above with drive 8
at its default no-idle setting. The order was stock, rotation, rotation
with LTO, then the reverse. The stock 3.11-3 build took 15.07 and 14.91
seconds, rotation alone took 14.35 and 14.48 seconds, and rotation with
LTO took 14.26 and 14.25 seconds. All directory screenshots matched.

For a write check, use fresh copies of the same blank disk and pass
`-keybuf '10 print 123456789\nsave"trial",8\n'` for 16 million cycles.
Stock and rotation with LTO produced byte-identical disk images and
screenshots. Verify the one-block PRG with `c1541 -list`.

## Further drive experiments

**Reduce [drive CPU scheduling](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/src/drive/drivecpu.c#L394-L433) overhead.**
Split clock advancement from the large instruction loop. For the
no-idle 1541, update the fractional accumulator, stop clock and last
clock even when the drive has already reached the new target. Enter
the interpreter only if instructions are due. Preserve the existing
last-clock write after execution on that path. Keep rotation and IEC
ordering unchanged. Compare drive instruction and bus traces through
reset, clock catch-up and two-drive transfers. Check ARM assembly for
extra register saves on the common path.

Alternate baseline and candidate in ABBA order with the same profiling
options. Include BASIC, scrolling, a disk read and a write to a disposable
image. Compare PAL speed, SDL presentations, CPU time and ALSA underruns.
Reject changes that alter the reference traces or disk contents.
