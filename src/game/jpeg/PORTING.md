# Road Rash IJG 6 decoder

This software is based in part on the work of the Independent JPEG Group.
The original copyright and license are retained in [README](README).

The reference is IJG version **6, 2-Aug-95**, mirrored at
<https://github.com/libjpeg-turbo/ijg/tree/jpeg-6>, commit
`bc79e0680a45d1ca330d690dae0340c8e17ab5e3`.
`ROADRASH.EXE` contains the same version and copyright strings at
`0x0046b9ac` and `0x0046b9b8`. Its decoder starts at `0x004244e0`.
Only the decompression translation units, shared support, and required headers
are included here. The compression programs and build tooling are not imported.

Changes from that source release:

- `jconfig.h` is the game's Win32 configuration. `boolean` is one byte, as
  established by the constructor at `0x00424570` and the 0x1a8-byte context.
  The library and its application-facing loader are compiled as C with MSVC's
  `-Gr` default calling convention. The original uses ECX/EDX argument passing
  throughout this library, including callback tables. Integer IDCT multiplier
  tables use `short`, verified by the word loads/stores in `0x004256a0` and
  `0x0042be30`.
- `jconfig.h` aliases four IJG utility names to the existing comparison/export
  names CeilDivide, AlignUp, CopyMemoryBlocks and ClearMemoryBlock. Their bodies
  are in `jutils.c`, with `jpegint.h`'s compatible long, sample-row, dimension and
  size signatures. The arithmetic, copies and clearing are unchanged; there is
  no forwarding wrapper or second implementation. The save checksum is separate
  in [SAVELOAD.C](../SAVELOAD.C).
- `addresses.h` records verified library bindings. Four repeated file-local
  names have FUNCTION annotations in their source files instead. These are
  comparison aliases; the historical Ghidra names are not silently renamed.
- `jmorecfg.h` disables multi-scan, progressive and block-smoothing support.
  The coefficient controller at `0x00424c90` rejects a full-image buffer, and
  `jpeg_start_decompress` at `0x00424970` reports JERR_NOT_COMPILED for multiple
  scans. The master at `0x00429210` likewise rejects progressive decoding.
- `jdmaster.c` clears the three low bits in the shared sample-range table and
  saturates at 248 rather than 255, matching `0x004293a0`. This also affects
  intermediate IDCT samples, not just the final RGB conversion.
- `jdcolor.c` writes RGB555 words in `ycc_rgb_convert`, matching `0x00425290`.
  The application provides a 1280-byte row stride and the image-placement
  offsets in `LoadImageFile @ 0x0041e430`.
- `jidctfst.c` follows the fast integer IDCT at `0x0042ad90`, which differs
  from the IJG 6 text in its shortcuts only: both passes test the seven AC
  terms one at a time with `== 0 &&`, and the DC-only stores run from the last
  element to the first, written as chained assignments. The arithmetic and the
  other inverse DCTs are unchanged IJG 6 code.

The upstream structures keep their original compiler layout, not a packed
reinterpretation of the source. `IMAGELOAD.C` asserts the full context and error
manager sizes and the critical offsets used by the binary's application glue.
No modern JPEG library or new runtime DLL is substituted.
