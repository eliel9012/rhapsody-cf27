/*
 * Play test tones through the system's own sound path (SoundKit).
 * build: cc -O -o tone tone.c -framework SoundKit
 * usage: tone rate channels milliseconds [leftHz [rightHz [times]]]
 *        tone file.snd [times]
 *        tone -v left right        set the volume (0 to -84 is the driver's)
 *        tone -m 0|1               speaker off or on
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#import <SoundKit/SoundKit.h>

static int
play(SNDSoundStruct *s, int times)
{
	int i, err;

	for (i = 0; i < times; i++) {
		err = SNDStartPlaying(s, i + 1, 0, 0, SND_NULL_FUN,
		    SND_NULL_FUN);
		if (!err)
			err = SNDWait(i + 1);
		if (err) {
			printf("sound error %d: %s\n", err, SNDSoundError(err));
			return 1;
		}
	}
	return 0;
}

int
main(int argc, char **argv)
{
	SNDSoundStruct *s;
	short *data, v;
	int rate, ch, ms, frames, i, c, err, l, r;
	unsigned int phase[2], step[2];

	if (argc == 4 && !strcmp(argv[1], "-v")) {
		err = SNDSetVolume(atoi(argv[2]), atoi(argv[3]));
		SNDGetVolume(&l, &r);
		printf("set %d, volume now %d %d\n", err, l, r);
		return err != 0;
	}
	if (argc == 3 && !strcmp(argv[1], "-m")) {
		err = SNDSetMute(atoi(argv[2]));
		SNDGetMute(&l);
		printf("set %d, speaker now %d\n", err, l);
		return err != 0;
	}
	if (argc >= 2 && argc <= 3) {
		err = SNDReadSoundfile(argv[1], &s);
		if (err) {
			printf("%s: %s\n", argv[1], SNDSoundError(err));
			return 1;
		}
		printf("%s: format %d, %d Hz, %d ch, %d bytes\n", argv[1],
		    s->dataFormat, s->samplingRate, s->channelCount,
		    s->dataSize);
		return play(s, argc == 3 ? atoi(argv[2]) : 1);
	}
	if (argc < 4) {
		printf("usage: tone rate channels ms [leftHz [rightHz [times]]]\n");
		return 2;
	}
	rate = atoi(argv[1]);
	ch = atoi(argv[2]);
	ms = atoi(argv[3]);
	step[0] = argc > 4 ? atoi(argv[4]) : 1000;
	step[1] = argc > 5 ? atoi(argv[5]) : step[0];
	frames = (int)((double)rate * ms / 1000);
	err = SNDAlloc(&s, frames * ch * 2, SND_FORMAT_LINEAR_16, rate, ch, 4);
	if (err) {
		printf("SNDAlloc: %s\n", SNDSoundError(err));
		return 1;
	}
	data = (short *)((char *)s + s->dataLocation);
	phase[0] = phase[1] = 0;
	for (i = 0; i < frames; i++)
		for (c = 0; c < ch; c++) {
			/* parabolic sine, half of full scale */
			double x = 2.0 * phase[c] / rate, y;

			y = x < 1 ? 4 * x * (1 - x) : -4 * (x - 1) * (2 - x);
			y = 0.775 * y + 0.225 * y * (y < 0 ? -y : y);
			v = (short)(16000 * y);
			data[i * ch + c] = v;
			phase[c] = (phase[c] + step[c]) % rate;
		}
	SNDSwapHostToSound(data, data, frames * ch, 1, SND_FORMAT_LINEAR_16);
	return play(s, argc > 6 ? atoi(argv[6]) : 1);
}
