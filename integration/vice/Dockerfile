FROM debian:bookworm-slim AS deps
RUN apt-get update && apt-get install -y --no-install-recommends \
    autoconf automake build-essential byacc dos2unix file flex libasound2-dev \
    libcurl4-openssl-dev libpulse-dev libevdev-dev libglib2.0-dev libosmesa6-dev \
    libpng-dev patch pkg-config texinfo xa65 zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

FROM deps AS check
WORKDIR /vice
COPY . .
RUN if test -f src/monitor/mon_input.h; then \
    sh src/revice/integration/vice/test-texture.sh && sh src/revice/integration/vice/test-pocketchip.sh; fi
RUN ./autogen.sh && ./configure --disable-arch --enable-headlessui --with-alsa \
    --disable-html-docs --disable-realdevice --disable-rs232 \
    && export MAKEFLAGS="-j$(nproc)" \
    && make -C src/drive drive.o drive-resources.o drive-snapshot.o \
    && make -C src/monitor \
    && make -C src/c64 psiddrv.h \
    && make -C src/c64 libc64sc.a libvsid.a vsid-stubs.o c64cpu.o \
    && make -C src/arch/shared/sounddrv libsounddrv.a \
    && ar t src/monitor/libmonitor.a | grep -qx mon_keymatrix.o \
    && ar t src/monitor/libmonitor.a | grep -qx mon_video.o \
    && ar t src/c64/libc64sc.a | grep -qx c64screen.o \
    && ar t src/c64/libvsid.a | grep -qx soundbustrace.o \
    && ar t src/arch/shared/sounddrv/libsounddrv.a | grep -qx asid_core.o
