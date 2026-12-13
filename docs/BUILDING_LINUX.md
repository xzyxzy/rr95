# Build rr95 for Linux and Steam Deck

On an x86-64 Linux PC or VM, run this from the rr95 source folder.

```bash
bash scripts/package_linux.sh
```

Copy `build/release-packages/rr95-linux-x64.tar.gz` to your PC or Steam Deck and [follow the setup steps](../README.md#linux-and-steam-deck). The same archive works on both. No build tools are needed on the Deck.

<details>
<summary>Build requirements</summary>

You'll need Bash, Bubblewrap (`bwrap`), `curl`, `flock`, `sha256sum`, `tar` and unprivileged user namespaces. The first run downloads a Debian 12 build environment into `build/portable/`. The script bundles SDL3, FluidSynth and `GM.sf2` and tests the extracted package.

</details>

<details>
<summary>Build and test locally with system libraries</summary>

Install GCC or Clang with C11 and C++17 support, CMake 3.24+, Ninja, Python 3.11+ and development files for liblzma and shared SDL3 3.4.20+. For MIDI, add pkg-config and FluidSynth 2.2+ development files.

```bash
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux
ctest --test-dir build/linux --output-on-failure
```

Run `build/linux/bin/rr95`. If needed, add `-DSDL3_DIR=/path/to/sdl3/lib/cmake/SDL3` to the first command to select a newer SDL3. CMake detects FluidSynth automatically. Use `-DRR95_FLUIDSYNTH=ON` to require it or `OFF` to disable it.

</details>

The bundled [menu fonts](SETTINGS.md#menu-fonts) need no setup.
