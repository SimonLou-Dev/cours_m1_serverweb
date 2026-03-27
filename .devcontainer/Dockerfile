FROM debian:bookworm-slim

ARG USERNAME=vscode
ARG USER_UID=1000
ARG USER_GID=${USER_UID}

# Toolchain C + outils reseau
RUN apt-get update && apt-get install -y --no-install-recommends \
    # Compilation
    build-essential \
    gcc \
    gdb \
    cmake \
    make \
    pkg-config \
    # Headers et libs reseau / websockets
    libwebsockets-dev \
    libssl-dev \
    # Outils reseau pour debug
    netcat-openbsd \
    curl \
    iproute2 \
    net-tools \
    # Utils
    git \
    man-db \
    valgrind \
    strace \
    # Nettoyage
    && rm -rf /var/lib/apt/lists/*

# User non-root
RUN groupadd --gid ${USER_GID} ${USERNAME} \
    && useradd --uid ${USER_UID} --gid ${USER_GID} -m ${USERNAME} \
    && apt-get update && apt-get install -y sudo \
    && echo "${USERNAME} ALL=(ALL) NOPASSWD:ALL" >> /etc/sudoers \
    && rm -rf /var/lib/apt/lists/*

USER ${USERNAME}
WORKDIR /workspace

