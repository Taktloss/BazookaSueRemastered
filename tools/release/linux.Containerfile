# Baumaschine für das Linux-Paket: AlmaLinux 8 (glibc 2.28), damit das Paket auch auf älteren Systemen
# läuft (Ubuntu 20.04, Debian 10 und neuer). Compiler aus gcc-toolset-13 (C++20); dessen libstdc++
# bindet neue Teile statisch ein, gebraucht wird nur die libstdc++ des Systems.
# SDL3 und NASM 3.02 werden aus den Quellen gebaut. Benutzt von tools/release/paket.sh.
FROM docker.io/library/almalinux:8

RUN dnf -y install dnf-plugins-core epel-release && dnf config-manager --set-enabled powertools && \
    dnf -y --setopt=strict=0 install gcc-toolset-13 cmake python3.11 git make xz zip unzip file perl \
        libX11-devel libXext-devel libXrandr-devel libXcursor-devel libXi-devel libXfixes-devel \
        libXScrnSaver-devel libXtst-devel libxkbcommon-devel wayland-devel wayland-protocols-devel mesa-libEGL-devel \
        mesa-libGL-devel mesa-libgbm-devel libdrm-devel alsa-lib-devel pulseaudio-libs-devel \
        pipewire-devel libdecor-devel dbus-devel systemd-devel ibus-devel && \
    dnf clean all && alternatives --set python3 /usr/bin/python3.11 && \
    git config --system safe.directory "*"

ARG SDL_VER=3.4.20
ARG NASM_VER=3.02
RUN source /opt/rh/gcc-toolset-13/enable && cd /tmp && \
    curl -sSfL https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL3-$SDL_VER.tar.gz | tar xz && \
    cmake -S SDL3-$SDL_VER -B sdl -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF && \
    cmake --build sdl -j && cmake --install sdl && \
    mkdir -p /usr/local/share/licenses/SDL3 && cp SDL3-$SDL_VER/LICENSE.txt /usr/local/share/licenses/SDL3/ && \
    curl -sSfL https://www.nasm.us/pub/nasm/releasebuilds/$NASM_VER/nasm-$NASM_VER.tar.xz | tar xJ && \
    cd nasm-$NASM_VER && ./configure -q && make -s -j && make -s install && \
    mkdir -p /usr/local/share/licenses/nasm && cp LICENSE /usr/local/share/licenses/nasm/ && \
    cd /tmp && rm -rf SDL3-* sdl nasm-*

ENV BASH_ENV=/opt/rh/gcc-toolset-13/enable
