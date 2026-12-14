# Build stage
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ make libcurl4-openssl-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN make -j"$(nproc)" && ./build/vtd_tests

# Run stage: small image with only the binary, config and CA certificates
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libcurl4 ca-certificates tzdata \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /src/build/vtd /usr/local/bin/vtd
COPY config ./config
# Journal, alerts and price cache live here: mount a volume to keep them.
VOLUME ["/app/data"]
ENV TZ=Asia/Ho_Chi_Minh
CMD ["vtd", "bot"]
