FROM ubuntu:24.04

RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates cmake g++ ninja-build \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .
RUN cmake --preset linux \
    && cmake --build --preset linux \
    && ctest --preset linux \
    && cmake --install build/linux

ENTRYPOINT ["scars"]
