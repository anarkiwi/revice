# Wiring revice into upstream VICE

Run from a clean upstream source root containing configure.ac. In the
VICE-Team/svn-mirror repository this is the vice subdirectory. For a release
archive, copy revice into src/revice before running the helper.

```sh
git submodule add https://github.com/anarkiwi/revice src/revice
src/revice/integration/vice/apply-wiring.sh
./autogen.sh
./configure --enable-headlessui --with-alsa --disable-arch
make -j"$(nproc)"
```

The helper checks the whole patch set before changing files. A failed check
means the tree needs reconciliation. Replaying an applied series only removes
generated monitor sources for regeneration with flex and byacc.

- common.patch wires Automake, ALSA, the extended dump callback, C64 screen
  and CIA hooks, VSID resources and silent checkpoint declarations.
- 3.10/monitor.patch targets upstream 3.10.0 and includes both logging fixes.
- mon-input/monitor.patch targets VICE 3.11, detected by src/monitor/mon_input.h.
  It retains upstream logging, checkpoint memory space switching and the
  dedicated VSID opcode fetch path. The monitor accepts both numeric and
  symbolic keymatrix commands. Send exactly five bytes for native 0x74
  (row, column, state, little-endian frame count). Revice batches use
  one count byte and three bytes per key. Do not pad either format.

When updating a pin, apply to a fresh tree, reconcile failed hunks, then
regenerate each patch with git diff relative to its upstream vice directory.
Keep the shared and profile file lists disjoint. Run the integration matrix
and the asid-vice headless image tests before importing the new sources.

## Checking idle ASID delivery

Capture an isolated ALSA loopback port with aseqdump. Play the following
BASIC line at normal speed in x64sc with ASID enabled, allow playback
to finish, then quit to emit the stop message.

```basic
FOR I=1 TO 15:POKE 54296,I:FOR J=1 TO 40:NEXT:NEXT
```

Run `awk -f integration/vice/check-asid.awk capture.txt` on the capture.
It checks each register and value, including the last write when the SID
goes idle. Standard and short messages can be tested in separate runs.

## PocketCHIP VICE 3.11 (SDL2)

See the [diskless session proposal and disk workload profile](pocketchip-next.md).

The `pocketchip-vice` 3.11-2 package uses SDL2. Its `pocketchip-x64`
launcher selects FastSID, mono ALSA at 44100 Hz, single size, no filter,
fullscreen and vsync off. The GTK3 patch below has no effect on this build.
[Earlier measurements](https://github.com/anarkiwi/pocketrechip/issues/18)
cover 3.9. For the installed 3.11 baseline, run from pocketrechip with an
idle desktop and device-local ROMs.

```sh
ssh pocketchip sudo -n bash -s -- 60000000 /usr/bin/pocketchip-x64 -pal \
    < tools/vice-bench.sh
```

### Optional drive dispatch and SDL2 profiling patches

Apply [drive-cycle.patch](patches/mon-input/drive-cycle.patch) to the
3.11 source before compiling. For simple 1541 images, also apply
[rotation.patch](patches/mon-input/rotation.patch). The normal wiring
script skips the PocketCHIP trials.

```sh
patch -F0 -p1 < src/revice/integration/vice/patches/mon-input/drive-cycle.patch
patch -F0 -p1 < src/revice/integration/vice/patches/mon-input/rotation.patch
```

The main CPU checks `drive_cycle_hook` inline after each instruction. Cache the
number of enabled no-idle drives and the unit for the single-drive case.
The next instruction rebuilds the selection after context creation, drive
enable or disable, idle mode changes or snapshot restoration. Keep the
synchronized multi-drive path and the order of CPU execution and disk
rotation. Rebuild all users of `drive.h` when applying the patch. When rebasing, check all writes to `enable` and `idling_method`,
including snapshot reads through pointers.

The 3.11 integration build compares the patched hook with the original for
all 4,096 combinations of four units, two enable states and four idle modes.
It checks dispatch, execution and rotation immediately after a
resource change and again with the cache populated.

For measurements, add [sdl-profile.patch](patches/mon-input/sdl-profile.patch)
to **both** builds and use the same
[PocketCHIP recipe](https://github.com/anarkiwi/x-chip-deb-repo/tree/16df77c/packaging/vice)
including its timing patch. Rebuild the SDL and drive archives before
relinking x64. Set `POCKETCHIP_VICE_STATS=1` or use the benchmark above.
Every 100 calls to `SDL_RenderPresent`, the profiler reports elapsed time,
full and partial refresh counts and mean wall times in microseconds for
conversion, upload, drawing and presentation. SDL can defer work to present.
These counts measure submissions, not physical screen refreshes.

### PocketCHIP comparison

Use the installed launcher's arguments and keep drive 8 in its default
no-idle mode. Run baseline, candidate, candidate, baseline for each
workload, 30 million PAL cycles per run. For scrolling, pass this additional
argument directly to the launcher on the board.

```sh
-keybuf '10 print 123456789:goto 10\nrun\n'
```

Discard the first 100-present window in each run. Divide the number of
remaining presents by their total elapsed time. Use the benchmark's
whole-run timer separately for PAL speed.

One PocketCHIP with the schedutil governor, SDL2 OpenGL and Mali-400
produced the following results. Each cell gives both runs in execution order
for that build. The uninstrumented rebuild matched the installed x64 SHA-256.

| Workload | Build | Presents/s | Overall PAL speed |
|---|---|---:|---:|
| BASIC prompt | Baseline | 14.59, 14.16 | 98.99%, 93.26% |
| BASIC prompt | Cached | 24.72, 24.02 | 99.47%, 99.51% |
| Scrolling | Baseline | 20.49, 19.83 | 99.38%, 96.66% |
| Scrolling | Cached | 26.65, 27.94 | 97.13%, 97.97% |

Mean submissions rose 70% at the prompt and 35% while scrolling. PAL
speed varied, particularly during stalls. All 5,000 profiled submissions
were full frames. In the baseline, conversion averaged about 1 ms, upload
1.2–1.4 ms and presentation 4.1–4.3 ms per submission after warmup.
A separate CPU-clock sample identified drive dispatch as a hot path.

Both builds loaded and listed the directory of a freshly formatted D64
on drive 8. Their exit screenshots at 12 million cycles were byte-identical.
Overall PAL speed was 80.18% and 81.41% respectively in this single pair.
Evaluate fast loaders, multi-drive operation and audio continuity before
adopting this in a package.

## Optional GTK3 OpenGL experiment (VICE 3.11 r46552)

The optional [texture patch](patches/mon-input/texture-reuse.patch) keeps
storage for each of the two field textures. A matching frame uses one
`glTexSubImage2D` in place of an image definition and four parameter calls
while VICE holds its canvas and render locks. The RGBA byte count stays
the same. Updating a texture still in use can stall the driver.

Build two GTK3 x64 binaries from the same source with identical options.
For the candidate only, run this from the VICE root before building.
The normal wiring script leaves both builds unchanged in this area.

```sh
patch -F0 -p1 < src/revice/integration/vice/patches/mon-input/texture-reuse.patch
```

On a clean renderer, `sh src/revice/integration/vice/test-texture.sh`
exercises the patched upload function with offscreen Mesa (libosmesa6-dev).
It checks allocation calls and reads pixels back across resizes, field
switches and context recreation. CI runs this separately from the headless
build.
