# FFmpeg's WMA decoder

The Windows Media Audio version 1 and 2 decoder of [FFmpeg](https://ffmpeg.org)
8.1.1 (`libavcodec/wmadec.c`, `wma.c`, `wma.h`, `wmadata.h`, `wma_freqs.c`,
`wma_common.c` and `aactab.c`'s scale factor codes), the codec of Halo 2
(MCC)'s main menu music (`sound\ui\main_menu_music\menu_music\in` and
`loop`: its chunks in `sounds_neutral.dat` are an AM_MEDIA_TYPE, a
WAVEFORMATEX of WMA version 2 and its packets), and of the Xbox maps' WMA
sounds (the multiplayer announcer in `shared.map`, the main menu music in
`mainmenu.map`: each permutation's chunk a whole ASF file, whose packets'
payloads `h2_sound_codec.c` gathers into WMA packets). Used by
`port/linux/game/halo2/h2_sound_codec.c`, which makes it Xbox ADPCM for the
sound cache as it does Halo 2's Opus sounds. LGPL-2.1-or-later: `COPYING.LGPLv2.1`
(also `LICENSES/LGPL-2.1-or-later.txt`); the files keep FFmpeg's licence
header.

Only what decoding WMA version 1 and 2 needs is kept, without libavcodec or
libavutil:
- `wma_tables.h`: the tables, gathered from the files above unchanged (but
  `static`, and `NB_LSP_COEFS` as `WMA_NB_LSP_COEFS`);
- `wma_decoder.c`: `wmadec.c` and `wma.c`'s decoding as they are, with its
  own bit reader, VLC decoding (a tree from the codes, or from the lengths
  as `ff_vlc_init_from_lengths` assigns them), inverse MDCT (FFmpeg's former
  `mdct_template.c`: pre-rotation, an inverse n/4-point FFT, post-rotation,
  its scale split between the rotations), sine windows and the float DSP
  helpers in C. No allocation: the decoder (`wma_decoder_size()`, some
  350 KB) lives in the caller's memory, one packet in, each decoded frame
  given to a callback.

Checked against the system's libavcodec 63.1.101 (`wmav2`) on the main menu
music's first loop (56.6 s, 2.49 M stereo samples): the same samples within
3.6e-7 (the float rounding of the two MDCTs), the first 2 x frame_len
samples (the decoder's delay) left out as libavcodec leaves them out.
Decode time on a desktop (Ryzen 9 7950X, 32-bit build, -O2): 0.10 s for the
56.6 s (0.18% of real time).
