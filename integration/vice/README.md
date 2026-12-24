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
