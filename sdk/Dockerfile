# syntax=docker/dockerfile:1
# SPDX-License-Identifier: GPL-3.0-or-later
FROM docker.io/library/debian:13@sha256:db311a288aef4e4e0a3c2c1de9a948150774c7a16ac449fc117c899faff8902c
ARG TARGETARCH
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl make xz-utils patchelf binutils-arm-none-eabi libisl23 libmpc3 libmpfr6 libgmp10 zlib1g libzstd1 && rm -rf /var/lib/apt/lists/*
RUN set -eu; case "${TARGETARCH:-$(uname -m)}" in \
      arm64|aarch64) interpreter=/lib/ld-linux-aarch64.so.1; sha=8b29249dcd685d0fa9833aac51eb76c4d4267990acde6aed782a22c9f3da0c56 ;; \
      amd64|x86_64) interpreter=/lib64/ld-linux-x86-64.so.2; sha=ae711d63f483282c7782546d503c382b82a1eb992f98a16069c57c6bff60305a ;; \
      *) exit 1 ;; \
    esac; \
    curl -fLsS -H 'Authorization: Bearer QQ==' "https://ghcr.io/v2/homebrew/core/arm-none-eabi-gcc/blobs/sha256:$sha" -o /tmp/cpm-gcc.tar.gz; \
    echo "$sha  /tmp/cpm-gcc.tar.gz" | sha256sum -c -; \
    mkdir -p /opt/cpm-gcc; \
    tar -xf /tmp/cpm-gcc.tar.gz -C /opt/cpm-gcc --strip-components=2 --exclude='./*.json'; \
    rm /tmp/cpm-gcc.tar.gz; \
    find /opt/cpm-gcc/bin /opt/cpm-gcc/libexec -type f -exec sh -c \
      'interp=$1; shift; for file do if patchelf --print-interpreter "$file" >/dev/null 2>&1; then patchelf --set-interpreter "$interp" "$file" || exit 1; fi; done' \
      sh "$interpreter" {} +; \
    mkdir -p /opt/cpm-gcc/arm-none-eabi/bin; \
    ln -sf /usr/bin/arm-none-eabi-as /opt/cpm-gcc/arm-none-eabi/bin/as; \
    ln -sf /usr/bin/arm-none-eabi-ld /opt/cpm-gcc/arm-none-eabi/bin/ld; \
    test "$(/opt/cpm-gcc/bin/arm-none-eabi-gcc -dumpfullversion)" = 16.2.0
ENV PATH="/opt/cpm-gcc/bin:${PATH}"
WORKDIR /out
ENTRYPOINT ["make", "-f", "/sdk/cpm-sdk.mk"]
