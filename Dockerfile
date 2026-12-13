# Build and test environment for the Pianoteq module.
#   - aarch64 cross toolchain: the module (dsp.so) and library stubs for the Move
#   - native gcc + python3: scripts/test.sh runs the module on the host against
#     the x86-64 Pianoteq plugin and checks module.json against the plugin
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
        gcc-aarch64-linux-gnu libc6-dev-arm64-cross binutils-aarch64-linux-gnu \
        gcc libc6-dev libstdc++6 python3 \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /work
