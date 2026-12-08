# Build rr95 for Windows x64

rr95 can be built as a native 64-bit Windows executable. The x86 build remains the default.

Install the [Windows build prerequisites](BUILDING.md), then run these commands from the source folder in PowerShell:

```powershell
python scripts/setup_tools.py --arch x64
python scripts/build.py --arch x64 --config Release --target rr95
```

Run `build\x64\release\bin\rr95.exe` with the files from [your copy of Road Rash](../README.md#play). The x64 build uses the Universal C Runtime, so it needs Windows 10 or later, or Windows 8.1 with the Universal C Runtime update (KB2999226).

## Tests

Use `--target rr95_portability_checks` to run the tests shared across architectures. Use `--target all` to build the game and its test executables without running them. Fixtures that use x86 assembly or depend on x86 record layouts are available only in the x86 build.

## Packaging

See [Package a local Windows x64 build](BUILDING.md#package-a-local-windows-x64-build).

## Compatibility

- **Career saves:** Win32 and Win64 use the same `.RRS` format. Both require at least the full 160-byte career record.
- **LAN:** Use builds of the same architecture for LAN races. Matching packet formats alone do not guarantee synchronized gameplay.
- **Game data:** Use trusted data from your copy of Road Rash. Both builds check course graph sizes and reject routes they cannot traverse safely. Both use the same far-texture color cache format (`TEXCACHE.DAT`).
