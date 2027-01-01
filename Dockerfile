# Builds and runs the VERN dedicated server.
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates cmake g++ git ninja-build && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY cmake cmake
COPY server server
COPY app/src/main/cpp app/src/main/cpp
RUN cmake -S server -B /build -G Ninja && cmake --build /build --target vern_server -j 2

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libstdc++6 && rm -rf /var/lib/apt/lists/* && useradd --no-create-home vern
COPY --from=build /build/vern_server /usr/local/bin/vern_server
USER vern
ENV PORT=10000
EXPOSE 10000
CMD ["vern_server"]
