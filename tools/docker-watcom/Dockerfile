FROM --platform=linux/amd64 debian:bookworm-slim

ENV DEBIAN_FRONTEND=noninteractive
ENV WATCOM=/opt/watcom
ENV PATH="${WATCOM}/binl64:${WATCOM}/binl:${PATH}"
ENV INCLUDE="${WATCOM}/h:${WATCOM}/h/nt"
ENV EDPATH="${WATCOM}/eddat"

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    curl \
    xz-utils \
    && rm -rf /var/lib/apt/lists/*

RUN mkdir -p /opt/watcom && \
    curl -fsSL "https://github.com/open-watcom/open-watcom-v2/releases/download/Current-build/ow-snapshot.tar.xz" \
    | tar -xJf - -C /opt/watcom && \
    ls -la /opt/watcom/binl64 /opt/watcom/binl

WORKDIR /work
CMD ["wcc386", "-?"]
