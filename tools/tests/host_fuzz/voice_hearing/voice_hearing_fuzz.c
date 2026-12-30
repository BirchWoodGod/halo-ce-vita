/*
VOICE_HEARING_FUZZ.C

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later

libFuzzer's entry for another machine's voice as this one hears it
(port/linux/src/voice.c's voice_heard and speaker_play; tools/test_host_fuzz.py
builds it): the frames a speaker's VOICE_DOWN messages carry, kept in its
jitter buffer (voice_jitter.c) and decoded by Opus as they are played, the
lost ones from the next one's FEC or concealed. The input is a run of
frames, each two bytes of sequence, a byte of the milliseconds that pass, a
byte of length and that many bytes, each copied into an allocation of its
own size (so that a read past it is caught).
*/

#include "../../../../port/linux/src/voice_jitter.h"
#include "../../../../port/third_party/opus/include/opus.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum
{
	RATE = 48000,
	FRAME = 960
};

static void play(OpusDecoder *decoder, struct voice_jitter *jitter, unsigned long now)
{
	int round;

	/* (as speaker_play: frames taken until the buffer says wait) */
	for (round = 0; round < VOICE_JITTER_SLOTS + 2; round++)
	{
		unsigned char packet[VOICE_JITTER_PACKET_SIZE];
		short pcm[FRAME];
		int length = 0, frames, result = voice_jitter_take(jitter, now, packet, &length);

		if (result == _voice_jitter_wait || result == _voice_jitter_end)
			break;
		if (length < 0 || length > VOICE_JITTER_PACKET_SIZE)
			abort();
		if (result == _voice_jitter_frame)
			frames = opus_decode(decoder, packet, length, pcm, FRAME, 0);
		else if (result == _voice_jitter_fec)
			frames = opus_decode(decoder, packet, length, pcm, FRAME, 1);
		else
			frames = opus_decode(decoder, NULL, 0, pcm, FRAME, 0);
		if (frames > FRAME)
			abort();
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static struct voice_jitter jitter;
	OpusDecoder *decoder;
	unsigned long now = 1000;
	size_t at = 0;
	int error = 0;

	decoder = opus_decoder_create(RATE, 1, &error);
	if (!decoder || error != OPUS_OK)
		return 0;
	voice_jitter_reset(&jitter);
	while (at + 4 <= size)
	{
		unsigned short sequence = (unsigned short)(data[at] | data[at + 1] << 8);
		int length = data[at + 3];
		unsigned char *frame;

		now += data[at + 2];
		at += 4;
		if (length > (int)(size - at))
			length = (int)(size - at);
		frame = malloc(length ? (size_t)length : 1);
		if (!frame)
			break;
		memcpy(frame, data + at, (size_t)length);
		at += (size_t)length;
		voice_jitter_put(&jitter, now, sequence, frame, length);
		free(frame);
		play(decoder, &jitter, now);
	}
	play(decoder, &jitter, now + 1000);
	opus_decoder_destroy(decoder);
	return 0;
}
