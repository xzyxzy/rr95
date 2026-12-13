# Build rr95 on Windows

[Build for Linux and Steam Deck](BUILDING_LINUX.md)

1. On 64-bit Windows, install [Python 3.11 or newer](https://www.python.org/downloads/windows/) and make sure `python` is on your PATH. [7-Zip](https://www.7-zip.org/) is optional: without it, setup extracts the compiler with `bsdtar` from PATH or the `tar.exe` built into Windows 10 and later.
2. [Download the rr95 source](https://github.com/xzyxzy/rr95/archive/refs/heads/main.zip) and unzip it. Open PowerShell in the folder that contains `scripts`.
3. Run these commands to download the build tools, compile rr95 and run the tests:

   ```powershell
   python scripts/setup_tools.py
   python scripts/build.py --config Release
   ```

Run `build\release\bin\rr95.exe` to play with the files from [your copy of Road Rash](../README.md#play).

**Optional debug build:** To step through the game in a debugger, run `python scripts/build.py --config Debug`.
You'll find the executable at `build\debug\bin\rr95.exe`.

**Windows x64 build:** Run `python scripts/setup_tools.py --arch x64` to add the project-local x64 compiler, or use `--arch all` to install both architectures. Then run `python scripts/build.py --arch x64 --config Release --target rr95` to build `build\x64\release\bin\rr95.exe`. The default remains x86. See [the x64 build guide](X64_PORT.md) for testing and packaging.

## Package a local Windows x64 build

Build the Release game and check that its executable and SDL3 DLL can start in a fresh folder with no compiler tools on `PATH`:

```bash
python scripts/build.py --arch x64 --config Release --target rr95_player_package_check
```

Build a Lite ZIP in `build/release-packages/`:

```bash
python scripts/package_release.py --arch x64
```

To build both `win64-lite` and `win64-full`, pass the optional data ZIP:

```bash
python scripts/package_release.py --arch x64 path/to/rr95data.zip
```

Both packages require your own Road Rash game data. The Full ZIP only adds optional `rr95data/` content. Omitting `--arch` still packages the x86 Release build with `win32` names. These commands do not publish a release.

Packaging also works in the unzipped source folder from step 2, which has no git history.

The win64 ZIP uses the Universal C Runtime, so it needs Windows 10 or later, or Windows 8.1 with the Universal C Runtime update (KB2999226).

<a id="test-menu-renderer"></a>
<details>
<summary>Test the Linux menu renderer on Windows</summary>

Windows normally uses GDI to draw menus and text. Linux uses rr95's own renderer automatically. To try it on Windows, run these commands after the Release build above.

```powershell
$cmake = (Get-Content .tools/paths.json -Raw | ConvertFrom-Json).cmake
& $cmake -DRR95_PORTABLE_GDI=ON build/release
python scripts/build.py --config Release
```

To switch back, repeat with `OFF`. See [menu fonts](SETTINGS.md#menu-fonts) for font options.

</details>
