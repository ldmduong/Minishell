FROM ubuntu:22.04

RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential cmake procps \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY CMakeLists.txt ./
COPY include/ include/
COPY src/ src/
COPY tests/ tests/
RUN cmake -S . -B build -DBUILD_TESTING=ON \
    && cmake --build build -j2 \
    && ctest --test-dir build --output-on-failure

ENTRYPOINT ["/app/build/minishell"]
