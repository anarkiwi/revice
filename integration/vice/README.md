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

## PocketCHIP trial with GTK3 OpenGL (VICE 3.11 r46552)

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

[Earlier PocketCHIP timings](https://github.com/anarkiwi/pocketrechip/issues/18)
cover 3.9. Establish a fresh baseline on an idle board using its local ROMs.
Confirm both launches use GTK3 OpenGL with Lima and the same ALSA settings.
From pocketrechip, substitute each installed binary in turn.

```sh
ssh pocketchip sudo -n bash -s -- 60000000 /opt/baseline/bin/x64 \
    -default -pal -fullscreen -VICIIvsync +VICIIdsize -VICIIfilter 0 \
    -sound -sounddev alsa -soundarg default -soundrate 22050 -soundoutput 1 \
    < tools/vice-bench.sh
```

Alternate baseline and candidate in ABBA order over several sets, keeping
the CPU governor and desktop constant. Compare paired PAL speeds and spread.
Repeat with the same scrolling workload. Check displayed frames, audio
underruns and visual output. At the speed cap, compare process CPU time per
emulated second. Keep the patch optional until gains exceed run variation
without extra skipped frames, audio glitches or rendering errors.
