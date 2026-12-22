FROM debian:bookworm-slim AS build
RUN apt-get update \
    && apt-get install -y --no-install-recommends g++ cmake make libssl-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY include ./include
COPY src ./src
COPY tests ./tests
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    && cmake --build /build --parallel 2

FROM build AS test
RUN groupadd --gid 10001 sales \
    && useradd --uid 10001 --gid sales --no-create-home --shell /usr/sbin/nologin sales \
    && chown -R sales:sales /build
USER 10001:10001
CMD ["ctest", "--test-dir", "/build", "--output-on-failure"]

FROM debian:bookworm-slim AS runtime
RUN apt-get update \
    && apt-get install -y --no-install-recommends libssl3 libstdc++6 \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd --gid 10001 sales \
    && useradd --uid 10001 --gid sales --no-create-home --shell /usr/sbin/nologin sales \
    && mkdir /data \
    && chown sales:sales /data
COPY --from=build /build/secure_sales /usr/local/bin/secure_sales
COPY licenses/OpenSSL-LICENSE /usr/share/licenses/secure-sales/OpenSSL-LICENSE
USER 10001:10001
WORKDIR /data
ENTRYPOINT ["/usr/local/bin/secure_sales"]
CMD ["--data", "/data"]
