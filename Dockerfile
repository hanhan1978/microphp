FROM debian:bookworm-slim@sha256:88200866dfff7ea7f5cbcb6ec7c8a701889efe6fe859fe64d6990e4b07ea4171

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates git make patch build-essential pkg-config python3 \
    libtool automake libusb-1.0-0-dev \
    gcc-arm-none-eabi=15:12.2.rel1-1 \
    libnewlib-arm-none-eabi=3.3.0-1.3+deb12u1 \
    libstdc++-arm-none-eabi-newlib=15:12.2.rel1-1+23 \
    cmake=3.25.1-1 ninja-build=1.11.1-2~deb12u1 \
    autoconf=2.71-3 bison=2:3.8.2+dfsg-1+b1 re2c=3.0-2 \
    && dpkg-query -W > /opt/build-packages.lock \
    && rm -rf /var/lib/apt/lists/*

ENV PICO_SDK_PATH=/opt/pico-sdk
RUN git init "$PICO_SDK_PATH" \
    && git -C "$PICO_SDK_PATH" remote add origin https://github.com/raspberrypi/pico-sdk.git \
    && git -C "$PICO_SDK_PATH" fetch --depth 1 origin 079c6f39023649b154152db30f1d781e884879bc \
    && git -C "$PICO_SDK_PATH" checkout --detach FETCH_HEAD \
    && git -C "$PICO_SDK_PATH" submodule update --init --depth 1 lib/tinyusb

RUN git init /opt/picotool-src \
    && git -C /opt/picotool-src remote add origin https://github.com/raspberrypi/picotool.git \
    && git -C /opt/picotool-src fetch --depth 1 origin 2041936441b48a3cc53ae3da9e805229fe8f4e18 \
    && git -C /opt/picotool-src checkout --detach FETCH_HEAD \
    && cmake -S /opt/picotool-src -B /opt/picotool-build -G Ninja \
       -DCMAKE_BUILD_TYPE=Release -DPICOTOOL_NO_LIBUSB=1 -DPICOTOOL_FLAT_INSTALL=1 \
    && cmake --build /opt/picotool-build --parallel 4 \
    && cmake --install /opt/picotool-build

WORKDIR /work
CMD ["bash"]
