# Builds the Linux download (tools/linux_package.py). Template: re-playbook/templates/tools/linux/Dockerfile.
# Every package here serves SDL2, OpenGL and the build itself; a game with more libraries (video, sound, network) adds
# their -devel packages to the dnf line and links them statically or checks that old systems have them.
# The base decides the oldest system the programs start on: they ask
# for the glibc they were linked against or a newer one. AlmaLinux 8 has 2.28 (2018), gets updates until 2029, and brings
# a current gcc as gcc-toolset. That covers Debian 10, Ubuntu 20.04, SteamOS 3 (Steam Deck) and everything newer.
FROM almalinux:8

# SDL2 opens the libraries of screen, sound and gamepads when it starts, so only their headers are needed here and the
# player's system needs only those it uses. No PipeWire: 0.3.6 is too old for SDL2, its PulseAudio side works.
RUN dnf -y install --setopt=install_weak_deps=False \
      gcc-toolset-13-gcc-c++ gcc-toolset-13-libstdc++-devel cmake make git \
      libX11-devel libXext-devel libXcursor-devel libXi-devel libXrandr-devel libXfixes-devel libXScrnSaver-devel \
      wayland-devel libxkbcommon-devel mesa-libGL-devel mesa-libEGL-devel \
      alsa-lib-devel pulseaudio-libs-devel dbus-devel systemd-devel \
      mesa-dri-drivers xorg-x11-server-Xvfb \
    && dnf clean all

ENV PATH=/opt/rh/gcc-toolset-13/root/usr/bin:$PATH \
    LD_LIBRARY_PATH=/opt/rh/gcc-toolset-13/root/usr/lib64

# SDL2 as a static library: one file per program. Distributions replace SDL2 by sdl2-compat over SDL3, so the version of
# the player's system would be anyone's guess. SDL_DYNAMIC_API=<libSDL2-2.0.so.0> still puts another one in its place.
ARG SDL2_VERSION=2.32.10
ARG SDL2_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
RUN curl -fsSL -o /tmp/sdl2.tar.gz \
      https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.tar.gz \
    && echo "$SDL2_SHA256  /tmp/sdl2.tar.gz" | sha256sum -c - \
    && mkdir /tmp/sdl2 && tar xzf /tmp/sdl2.tar.gz -C /tmp/sdl2 --strip-components=1 \
    && cmake -S /tmp/sdl2 -B /tmp/sdl2/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/sdl2 \
         -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF \
    && cmake --build /tmp/sdl2/build --parallel "$(nproc)" \
    && cmake --install /tmp/sdl2/build \
    && cp /tmp/sdl2/LICENSE.txt /opt/sdl2/LICENSE.txt \
    && rm -rf /tmp/sdl2 /tmp/sdl2.tar.gz
