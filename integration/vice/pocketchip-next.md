# Next PocketCHIP VICE 3.11 experiments

Prioritize drive timing on disk workloads. Keep [cached drive dispatch](patches/mon-input/drive-cycle.patch)
in the baseline and test each change separately. The [SDL2 results](README.md#pocketchip-comparison)
show more presentations while a directory load still runs below real time.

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
