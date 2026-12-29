# CELT 0.11.0 (MCC's Halo CE sounds)

CELT, by Jean-Marc Valin, Timothy B. Terriberry, CSIRO, the Xiph.Org
Foundation, Gregory Maxwell, Mark Borgerding and the other contributors,
under the BSD license in `COPYING`.

Upstream: Xiph's own release,
<https://downloads.xiph.org/releases/celt/celt-0.11.0.tar.gz>, SHA-256
`c94d4d34f5a2caa1574b1a94869202cacd959b55f643a8bafe0660008acad9c3`
(SHA-1 `d15f41ddf083858005ef32f9d62d93f644332029` and MD5
`c40d0c96f216e01a50c2c87719141190`, as Xiph's `SHA1SUMS` and `MD5SUMS`
beside it give). This is our own copy from Xiph's release, not anyone
else's vendored one.

It decodes FMOD's CELT, the codec of the dialogue, music and streamed
sounds of MCC's Halo CE (`halo1\sound\pc\sounds_dialogs*.fsb`,
`sounds_music.fsb`, `sounds_stream.fsb`, `sounds_debug.fsb`): FMOD's frames
are CELT 0.11.0's bitstream (`0x80000010`). Opus's CELT
(`port/third_party/opus`) is a later codec and does not decode them, and
CELT 0.11.1 decodes them differently. MCC's Halo 2 and Halo 3 sounds are
not CELT.

Only the library's own files in `libcelt/` are kept, unchanged: the files
`sources.txt` lists and their headers. The tests, the tools, `testcelt.c`,
`dump_modes.c`, `header.c` and `celt_header.h`, the fixed-point DSP headers
and the static modes are left out (FMOD's mode, 44100 Hz with 512 samples a
frame, is a custom one).

`celt_port.h` is ours. The builds include it before each of the library's
files (`CELT_FLAGS` and `celt_sources` in tools/linux_build.py): it sets the
configuration (floating point, `CUSTOM_MODES`, `CUSTOM_MODES_ONLY`,
`ENABLE_POSTFILTER`, `VAR_ARRAYS`, `HAVE_LRINTF`, `HAVE_LRINT`), gives each
of the library's external names a `celt011_` prefix so that they do not
meet Opus's CELT, and routes the library's few allocations (the mode's,
made once: about 6 KB) to the port's. The port's face on it is
`port/linux/game/halo2/fsb_celt.c` (`fsb_celt.h`), built only with Halo 2
mode (the desktop builds, the 64-bit Android app and the Halo 2 servers);
the consoles do not build Halo 2 mode.

To check a copy: unpack the tarball and compare `libcelt/` with it; every
file here but `celt_port.h`, `README.md` and `sources.txt` is the same.
When the prefix list needs remaking (a new name), build the library and
list what its objects define (`nm -g`).
