# syntax=docker/dockerfile:1

FROM ubuntu:26.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      build-essential \
      cmake \
      ninja-build \
      python3 \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src

COPY src/ src/
COPY tools/ tools/
COPY data/ data/

RUN cmake -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_LIBDIR=lib \
      -DULTRA_BUILD_EXAMPLES=OFF \
      -DULTRA_BUILD_TESTS=OFF \
      -B build src \
 && cmake --build build \
 && cmake --install build --prefix /opt/ultra


FROM builder AS playground-build

RUN cmake -DULTRA_BUILD_EXAMPLES=ON -B build src \
 && cmake --build build \
 && mkdir -p /opt/ultra/examples \
 && cp -a build/examples/. /opt/ultra/examples/ \
 && rm -rf /opt/ultra/examples/CMakeFiles /opt/ultra/examples/cmake_install.cmake


FROM builder AS test-build

RUN apt-get update \
 && apt-get install -y --no-install-recommends gjs \
 && rm -rf /var/lib/apt/lists/*

RUN cmake -DULTRA_BUILD_TESTS=ON -B build src \
 && cmake --build build


FROM test-build AS test

RUN ctest --test-dir build/test --no-tests=error --output-on-failure


FROM ubuntu:26.04 AS runtime

RUN apt-get update \
 && apt-get install -y --no-install-recommends tini \
 && rm -rf /var/lib/apt/lists/* \
 && mkdir -p /work && chown ubuntu:ubuntu /work

COPY LICENSE /usr/local/share/doc/ultra/LICENSE
COPY src/third_party/echarts/LICENSE /usr/local/share/doc/ultra/ECharts-LICENSE
COPY src/third_party/echarts/NOTICE /usr/local/share/doc/ultra/ECharts-NOTICE
COPY src/third_party/CLI11/LICENSE /usr/local/share/doc/ultra/CLI11-LICENSE


FROM runtime AS wopr

COPY --from=builder /opt/ultra/bin/wopr /usr/local/bin/wopr

USER ubuntu
WORKDIR /work

ENTRYPOINT ["/usr/bin/tini", "--", "/usr/local/bin/wopr"]
CMD ["--help"]


FROM runtime AS playground

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      cmake \
      g++ \
      make \
      ninja-build \
      python3 \
 && rm -rf /var/lib/apt/lists/*

COPY --from=builder /opt/ultra/bin/ /usr/local/bin/
COPY --from=builder /opt/ultra/include/ /usr/local/include/
COPY --from=builder /opt/ultra/lib/ /usr/local/lib/
COPY --from=playground-build /opt/ultra/examples/ /opt/ultra/examples/
COPY --from=builder /src/src/examples/ /opt/ultra/examples/src/
COPY --from=builder /src/data/ /opt/ultra/data/
COPY --from=builder /src/src/wopr/*.py /opt/ultra/wopr/

RUN mkdir -p /usr/local/include/kernel \
 && ln -s ../ultra.h /usr/local/include/kernel/ultra.h

ENV ULTRA_HOME=/opt/ultra \
    ULTRA_DATA=/opt/ultra/data \
    ULTRA_EXAMPLES=/opt/ultra/examples

USER ubuntu
WORKDIR /work

ENTRYPOINT ["/usr/bin/tini", "--"]
CMD ["/bin/bash"]
