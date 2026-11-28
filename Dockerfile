# =============================================================================
#  sarpEngine — Multi-Stage Dockerfile (C++20 + Drogon + PostgreSQL libpq)
#  Stage 1 (builder): Compiles C++20 source with CMake & Ninja/Make (-O2 -Wall -Wextra -Werror)
#  Stage 2 (runtime): Minimal Debian Bookworm Slim running unprivileged user `sarp`
# =============================================================================

FROM debian:bookworm-slim AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        pkg-config \
        libpq-dev \
        libjsoncpp-dev \
        libssl-dev \
        libargon2-dev \
        uuid-dev \
        zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /build

COPY CMakeLists.txt ./CMakeLists.txt
COPY include ./include
COPY src ./src
COPY config.json ./config.json

RUN cmake -B build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build -j"$(nproc)" \
    && test -x /build/build/sarp_engine

# -----------------------------------------------------------------------------
#  STAGE 2: RUNTIME
# -----------------------------------------------------------------------------
FROM debian:bookworm-slim AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates \
        libpq5 \
        libjsoncpp25 \
        libssl3 \
        libargon2-1 \
        libuuid1 \
        zlib1g \
    && rm -rf /var/lib/apt/lists/*

RUN groupadd --gid 1000 sarp \
    && useradd --uid 1000 --gid 1000 --create-home --home-dir /opt/sarp-engine --shell /bin/bash sarp

WORKDIR /opt/sarp-engine

COPY --from=builder --chown=sarp:sarp /build/build/sarp_engine ./sarp_engine
COPY --chown=sarp:sarp config.json ./config.json
COPY --chown=sarp:sarp sql ./sql

RUN mkdir -p /opt/sarp-engine/logs && chown -R sarp:sarp /opt/sarp-engine

USER sarp

EXPOSE 8080

CMD ["./sarp_engine"]
