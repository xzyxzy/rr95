# Build rr95 for Windows x64

rr95 can be built as a native 64-bit Windows executable. The x86 build remains the default.

Install the [Windows build prerequisites](BUILDING.md), then run these commands from the source folder in PowerShell:

```powershell
python scripts/setup_tools.py --arch x64
python scripts/build.py --arch x64 --config Release --target rr95
```

Run `build\x64\release\bin\rr95.exe` with the files from [your copy of Road Rash](../README.md#play). The x64 build uses the Universal C Runtime, so it needs Windows 10 or later, or Windows 8.1 with the Universal C Runtime update (KB2999226).

Far texture colors work on x64 too. The x64 build writes the same `TEXCACHE.DAT` as the x86 build.

**Tests:** Use `--target rr95_portability_checks` instead of `--target rr95` to run the supported x64 tests, 72 of them. The full test suite, 130 tests, passes only on x86. A build with no target also works on x64; it leaves out `compiler_behavior`, `race_detail`, `city_pedestrian_fix` and `far_texture_colors`, which build only for x86. A full x64 CTest run then passes 123 of 127 tests: `skip_intro_credits`, `rider_aggression`, `shim_imports` and `runtime_package` still expect x86.

**Packaging:** See [Package a local Windows x64 build](BUILDING.md#package-a-local-windows-x64-build).
