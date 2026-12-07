# Build rr95 on Windows

1. On 64-bit Windows, install [Python 3.11 or newer](https://www.python.org/downloads/windows/) and [7-Zip](https://www.7-zip.org/). Make sure `python` is on your PATH.
2. [Download the rr95 source](https://github.com/xzyxzy/rr95/archive/refs/heads/main.zip) and unzip it. Open PowerShell in the folder that contains `scripts`.
3. Run these commands to download the build tools, compile rr95 and run the tests:

   ```powershell
   python scripts/setup_tools.py
   python scripts/build.py --config Release
   ```

Run `build\release\bin\rr95.exe` to play with the files from [your copy of Road Rash](../README.md#play).

**Optional debug build:** To step through the game in a debugger, run `python scripts/build.py --config Debug`.
You'll find the executable at `build\debug\bin\rr95.exe`.
