#!/usr/bin/env bash
# Build and test a portable x86-64 package in two Debian 12 filesystems.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $(uname -sm) == 'Linux x86_64' ]] || { echo 'Run on x86-64 Linux.' >&2; exit 1; }
for tool in bwrap curl flock sha256sum tar; do
    command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
cache=$PWD/build/portable
out=$PWD/build/release-packages
mkdir -p "$cache" "$out"
exec 9>"$cache/lock"
flock 9

fetch() {
    local file=$cache/$1
    if [[ ! -f $file ]] || ! echo "$2  $file" | sha256sum -c --status; then
        curl -fL --retry 3 "$3" -o "$file.part"
        echo "$2  $file.part" | sha256sum -c -
        mv "$file.part" "$file"
    fi
}
fetch root.tar.gz b1dd3d113aab1041fd80cc61d9db7ffbc058f756bf46fc149a0d9aa8b85935f4 \
    https://raw.githubusercontent.com/debuerreotype/docker-debian-artifacts/865e49bb5782df1fa4b4c4d8d474e3583b67bfda/bookworm/slim/oci/blobs/rootfs.tar.gz
fetch sdl.tar.gz f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f \
    https://www.libsdl.org/release/SDL3-3.4.20.tar.gz
fetch fluid.tar.gz d734e4cf488be763cf123e5976f3154f0094815093eecdf71e0e9ae148431883 \
    https://deb.debian.org/debian/pool/main/f/fluidsynth/fluidsynth_2.3.1.orig.tar.gz

for dir in root clean; do
    if [[ ! -f $cache/$dir/.extracted ]]; then
        mkdir -p "$cache/$dir"
        tar --no-same-owner -xf "$cache/root.tar.gz" -C "$cache/$dir"
        touch "$cache/$dir/.extracted"
    fi
done
sandbox=(bwrap --unshare-all --uid 0 --gid 0 --die-with-parent --clearenv
    --setenv PATH /usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin --setenv HOME /root
    --chdir /)
builder=("${sandbox[@]}" --bind "$cache/root" / --proc /proc --dev /dev)
if [[ ! -f $cache/root/.installed || ! -f $cache/root/usr/include/lzma.h ]]; then
    "${builder[@]}" --share-net --ro-bind /etc/resolv.conf /etc/resolv.conf bash -e <<'SETUP'
echo 'APT::Sandbox::User "root";' > /etc/apt/apt.conf.d/99local
apt-get update
apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config python3 patchelf libglib2.0-dev liblzma-dev \
    libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev \
    libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev \
    libdrm-dev libgbm-dev libgl-dev libgles-dev libegl-dev
touch /.installed
SETUP
fi

"${builder[@]}" --ro-bind "$PWD" /src --tmpfs /src/build --tmpfs /pack \
    --ro-bind "$cache/sdl.tar.gz" /sdl.tar.gz --ro-bind "$cache/fluid.tar.gz" /fluid.tar.gz \
    bash -eo pipefail <<'BUILD'
export CMAKE_BUILD_PARALLEL_LEVEL=4
if [[ ! -f /.libraries || /src/scripts/package_linux.sh -nt /.libraries ]]; then
    tar xf /sdl.tar.gz
    tar xf /fluid.tar.gz
    common=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib)
    cmake -S SDL3-3.4.20 -B sdl "${common[@]}" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_TEST_LIBRARY=OFF
    cmake --build sdl --target install
    # SDL handles audio output. FluidSynth only renders MIDI into memory.
    cmake -S fluidsynth-2.3.1 -B fluid "${common[@]}" \
        -Denable-{alsa,pulseaudio,pipewire,dbus,systemd,openmp,libsndfile,network,oss,aufile}=OFF
    cmake --build fluid --target install
    ldconfig
    touch /.libraries
fi
cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRR95_FLUIDSYNTH=ON
cmake --build /build --target rr95 rr95_midi_synth_tests
mkdir -p /pack/rr95/licenses
cd /pack/rr95
cp /build/bin/rr95 /src/{LICENSE,README.md} .
# Keep the local guides and notices linked from the README available offline.
(cd /src && cp --parents docs/{BUILDING,BUILDING_LINUX,SETTINGS,X64_PORT}.md docs/images/features.png \
    assets/rr95-{dark,light}.webp assets/rr95data/FONTS/LICENSE-Liberation.txt \
    src/game/jpeg/README third_party/dr_mp3/LICENSE.txt /pack/rr95/)
tar -C /src/assets --exclude='windows-fonts*' --exclude=SOUNDFONTS -cf - rr95data | tar xf -
cp /src/assets/rr95data/FONTS/windows-fonts.bin rr95data/FONTS/
mkdir -p rr95data/SOUNDFONTS/default
cp /build/bin/rr95data/SOUNDFONTS/default/GM.sf2 rr95data/SOUNDFONTS/default/
cp -L /usr/local/lib/{libSDL3.so.0,libfluidsynth.so.3} .
cp -L /usr/lib/x86_64-linux-gnu/{libglib-2.0.so.0,libpcre2-8.so.0,liblzma.so.5} .
for lib in libfluidsynth.so.3 libglib-2.0.so.0; do
    patchelf --set-rpath '$ORIGIN' "$lib"
done
cp /SDL3-3.4.20/LICENSE.txt licenses/SDL3.txt
cp /fluidsynth-2.3.1/LICENSE licenses/FluidSynth.txt
cp /usr/share/doc/libglib2.0-0/copyright licenses/GLib.txt
cp /usr/share/doc/libpcre2-8-0/copyright licenses/PCRE2.txt
cp /usr/share/doc/liblzma5/copyright licenses/liblzma.txt
cp /usr/share/common-licenses/LGPL-2* licenses/
tar -C /pack -czf /rr95-linux-x64.tar.gz rr95
BUILD

# Check the extracted archive without any development libraries installed.
archive=rr95-linux-x64.tar.gz
"${sandbox[@]}" --ro-bind "$cache/clean" / --dev /dev --proc /proc --tmpfs /tmp \
    --ro-bind "$cache/root/$archive" /tmp/package.tar.gz \
    --ro-bind "$cache/root/build/bin/rr95_midi_synth_tests" /tmp/midi-test bash -e <<'TEST'
cd /tmp
tar xf /tmp/package.tar.gz
test -s rr95/rr95data/FONTS/windows-fonts.bin
test ! -e rr95/rr95data/FONTS/windows-fonts-missing.txt
ldd /tmp/rr95/rr95 > deps
for lib in libSDL3.so.0 libfluidsynth.so.3 libglib-2.0.so.0 libpcre2-8.so.0 liblzma.so.5; do
    grep -F "$lib => /tmp/rr95/$lib " deps
done
./rr95/rr95 --help
cp /tmp/midi-test rr95/
mkdir -p /tmp/user/soundfonts
touch /tmp/user/soundfonts/FluidR3_GM.sf2
XDG_DATA_HOME=/tmp/user ./rr95/midi-test
TEST
mv "$cache/root/$archive" "$out/$archive"
echo "$out/$archive"
