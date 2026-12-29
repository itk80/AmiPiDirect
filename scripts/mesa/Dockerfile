FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential meson ninja-build pkg-config python3 python3-mako python3-yaml python3-packaging \
    bison flex libdrm-dev libexpat1-dev zlib1g-dev curl xz-utils ca-certificates time binutils \
 && rm -rf /var/lib/apt/lists/*
