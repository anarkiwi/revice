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

One 60-million-cycle PAL run on PocketCHIP with the stock 3.11-2 launcher
took 62.62 seconds (97.25% overall). The eleven 250-frame samples reported
171–187 skipped late updates each. Count successful presents separately
before inferring displayed FPS from emulation speed.

### Proposed SDL2 upload changes

In [video_canvas_refresh](https://github.com/VICE-Team/svn-mirror/blob/1795d399fb1aab72633e32e611c9069b291bc902/vice/src/arch/sdl/video_sdl2.c#L841-L940),
VICE converts pixels into a surface and uploads the entire surface to a
streaming texture. First record the SDL2 driver, the fraction of full
refreshes and time spent converting, uploading and presenting. Aggregate
per reporting interval to limit logging overhead.

* For full progressive x64 frames with unfiltered 1×1 output, test rendering
  directly into a locked streaming texture using the returned pitch. Lock
  only when the renderer writes every pixel. Recreate textures before locking.
  Preserve the surface path on lock failure. After bypassing the surface,
  rebuild it from the complete source before any partial refresh.
* If partial updates dominate, keep the surface authoritative and upload
  the dirty rectangle with its pixel offset and original pitch. VICE swaps
  textures after each present, so include the previous refresh's damage
  when updating the older texture. Initialize both textures with full uploads
  and invalidate both after recreation or upload errors. Keep interlaced
  output on the existing path.

Test each change independently against the same package build. Compare
pixel readbacks after disjoint updates, resize, menu transitions and a
full-to-partial refresh. Alternate baseline and candidate in ABBA order
with identical launcher flags, CPU governor and desktop. Compare paired
PAL speeds and late updates on BASIC and a scrolling workload. Check audio
underruns and CPU time per emulated second, especially at the speed cap.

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
