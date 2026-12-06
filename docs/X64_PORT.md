# Build rr95 for Windows x64

rr95 can be built as a native 64-bit Windows executable. The x86 build remains the default.

Install the [Windows build prerequisites](BUILDING.md), then run these commands from the source folder in PowerShell:

```powershell
python scripts/setup_tools.py --arch x64
python scripts/build.py --arch x64 --config Release --target rr95
```

Run `build\x64\release\bin\rr95.exe` with the files from [your copy of Road Rash](../README.md#play).

**Tests:** Use `--target rr95_portability_checks` instead of `--target rr95` to run the supported x64 tests. The full test suite is only available on x86.

**Packaging:** See [Package a local Windows x64 build](BUILDING.md#package-a-local-windows-x64-build).
