# Cross-build image for the R36S (aarch64, glibc 2.31 toolchain).
#   docker build -t nfs4-arm64-builder:20.04 tools/r36s
FROM ubuntu:20.04
ENV DEBIAN_FRONTEND=noninteractive
RUN dpkg --add-architecture arm64 \
 && sed -i 's/^deb /deb [arch=amd64] /' /etc/apt/sources.list \
 && printf '%s\n' \
    'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports focal main universe' \
    'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports focal-updates main universe' \
    'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports focal-security main universe' \
    > /etc/apt/sources.list.d/arm64.list \
 && apt-get update \
 && apt-get install -y --no-install-recommends gcc-aarch64-linux-gnu binutils binutils-aarch64-linux-gnu \
    pkg-config python3 qemu-user libsdl2-dev:arm64 libgles2-mesa-dev:arm64 libegl1-mesa-dev:arm64 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /project
