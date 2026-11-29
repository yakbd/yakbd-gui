# Image for tools/win-build.sh (the Windows x64 cross build on Linux): tools only. Qt, the llvm-mingw toolchain and
# the sources live in the cache folder win-build.sh mounts at /cache, so the image stays small.
#   docker build -t yakbd-gui-win-cross -f tools/docker/win-cross.Dockerfile tools/docker
FROM debian:trixie
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      ca-certificates curl git 7zip xz-utils zip unzip cmake ninja-build file \
      g++ libgl-dev libegl-dev libxkbcommon-dev libxkbcommon-x11-0 libfontconfig1 libfreetype6 \
      libglib2.0-0t64 libdbus-1-3 libx11-xcb1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 \
      libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 \
      libxrender1 libxi6 libsm6 libice6 \
 && rm -rf /var/lib/apt/lists/*
