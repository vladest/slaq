FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential ca-certificates cmake dpkg-dev file ninja-build pkg-config \
    libgl-dev libegl-dev libglvnd-dev libopengl-dev libvulkan-dev libxkbcommon-dev \
    libwebkit2gtk-4.1-dev libva-dev libpulse-dev libasound2-dev \
    libxcb-cursor0 libxcb-icccm4 libxcb-keysyms1 libxcb-image0 libxcb-render-util0 \
    libxcb-xkb1 libxcb-xinerama0 libxkbcommon-x11-0 \
    && rm -rf /var/lib/apt/lists/*
# Jammy's CMake 3.22 predates the Qt 6.12 SDK's CMake 3.25 minimum.
RUN apt-get update && apt-get install -y --no-install-recommends python3-pip libxcb-shape0 \
    && python3 -m pip install --no-cache-dir cmake==3.31.6 \
    && rm -rf /var/lib/apt/lists/*
