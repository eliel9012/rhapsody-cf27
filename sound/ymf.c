/*
 * Yamaha DS-1 family (YMF724/740/744/754) playback, hardware layer (C code).
 *
 * Register names, the start-up sequence and the low pass filter tables
 * follow OpenBSD sys/dev/pci/yds.c and ydsreg.h:
 *
 * Copyright (c) 2000, 2001 Kazuki Sakamoto and Minoura Makoto.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include <sys/types.h>
#include "ymf.h"
#include "microcode/yds_hwmcode.h"	/* run fetch-microcode.sh */

extern void IODelay(unsigned int microseconds);

#define R_INTFLAG	0x0004
#define R_GLOBALCTRL	0x0008
#define R_AC97CMD	0x0060	/* data 0x60, address 0x62 */
#define R_AC97STATDATA	0x0064
#define R_AC97STATADDR	0x0066
#define R_DACVOL	0x0084
#define R_STATUS	0x0100
#define R_CTRLSELECT	0x0104
#define R_MODE		0x0108
#define R_CONFIG	0x0114
#define R_PLAYCTRLSIZE	0x0140
#define R_WORKSIZE	0x014c
#define R_MAPOFREC	0x0150
#define R_MAPOFEFFECT	0x0154
#define R_PLAYCTRLBASE	0x0158
#define R_RECCTRLBASE	0x015c
#define R_EFFCTRLBASE	0x0160
#define R_WORKBASE	0x0164
#define R_DSPRAM	0x1000
#define R_CTRLRAM	0x4000

#define STAT_WORK	0x00000002
#define STAT_TINT	0x00008000
#define STAT_INT	0x80000000
#define MODE_ACTV	0x00000001
#define MODE_ACTV2	0x00000002
#define MODE_RESET	0x00010000
#define AC97_READ	0x8000
#define AC97_BUSY	0x8000

#define FMT_8BIT	0x80000000
#define FMT_STEREO	0x00010000
#define FMT_RIGHT	0x00000001

#define WORK_BYTES	1024
#define UNITY		0x40000000

/* playback bank fields */
enum {
	PB_FORMAT, PB_LOOPDEFAULT, PB_BASE, PB_LOOPSTART, PB_LOOPEND,
	PB_LOOPFRAC, PB_DELTAEND, PB_LPFKEND, PB_EGGAINEND, PB_LGAINEND,
	PB_RGAINEND, PB_EFF1END, PB_EFF2END, PB_EFF3END, PB_LPFQ, PB_STATUS,
	PB_NUMFRAMES, PB_LOOPCOUNT, PB_START, PB_STARTFRAC, PB_DELTA, PB_LPFK,
	PB_EGGAIN, PB_LGAIN, PB_RGAIN, PB_EFF1, PB_EFF2, PB_EFF3, PB_LPFD1,
	PB_LPFD2
};

#define RD32(r)		(*(volatile unsigned int *)(y->mmio + (r)))
#define RD16(r)		(*(volatile unsigned short *)(y->mmio + (r)))
#define WR32(r, v)	(RD32(r) = (v))
#define WR16(r, v)	(RD16(r) = (v))

void
ymf_setup_memory(ymf_t *y, void *ctrl, unsigned int phys)
{
	unsigned int *p = (unsigned int *)ctrl;
	unsigned int off;
	int i, v, b;

	for (i = 0; i < YMF_CTRL_BYTES / 4; i++)
		p[i] = 0;
	/* work area, then the voice table (65 words), then 4 banks */
	y->work_phys = phys;
	off = WORK_BYTES;
	y->table = p + off / 4;
	y->table_phys = phys + off;
	off += 512;
	for (v = 0; v < 2; v++)
		for (b = 0; b < 2; b++) {
			y->bank[v][b] = p + off / 4;
			y->bank_phys[v][b] = phys + off;
			off += YMF_BANK_WORDS * 4;
		}
	/* the two banks of a voice are consecutive */
	y->table[1] = y->bank_phys[0][0];
	y->table[2] = y->bank_phys[1][0];
}

static int
disable_dsp(ymf_t *y)
{
	int i;

	if (RD32(R_CONFIG))
		WR32(R_CONFIG, 0);
	for (i = 0; i < 250000; i++) {
		if (!(RD32(R_STATUS) & STAT_WORK))
			return 0;
		IODelay(1);
	}
	return -1;
}

static int
upload(ymf_t *y, int reg, const u_int32_t *code, int words)
{
	int i, bad = 0;

	for (i = 0; i < words; i++)
		WR32(reg + i * 4, code[i]);
	for (i = 0; i < words; i++)
		if (RD32(reg + i * 4) != code[i])
			bad++;
	return bad;
}

int
ymf_load_microcode(ymf_t *y, int *words)
{
	const u_int32_t *ctrl;
	int dn, cn, bad;

	if (y->is_1e) {
		ctrl = yds_ds1e_ctrl_mcode;
		cn = sizeof(yds_ds1e_ctrl_mcode) / 4;
	} else {
		ctrl = yds_ds1_ctrl_mcode;
		cn = sizeof(yds_ds1_ctrl_mcode) / 4;
	}
	dn = sizeof(yds_dsp_mcode) / 4;

	WR32(R_DACVOL, 0);
	if (disable_dsp(y))
		return -1;
	WR32(R_MODE, MODE_RESET);
	WR32(R_MODE, 0);
	WR32(R_MAPOFREC, 0);
	WR32(R_MAPOFEFFECT, 0);
	WR32(R_PLAYCTRLBASE, 0);
	WR32(R_RECCTRLBASE, 0);
	WR32(R_EFFCTRLBASE, 0);
	WR32(R_WORKBASE, 0);
	WR16(R_GLOBALCTRL, RD16(R_GLOBALCTRL) & ~0x0007);

	bad = upload(y, R_DSPRAM, yds_dsp_mcode, dn);
	bad += upload(y, R_CTRLRAM, ctrl, cn);
	*words = dn + cn;
	return bad;
}

void
ymf_start_dsp(ymf_t *y)
{
	WR32(R_CONFIG, 1);
	IODelay(10000);
	WR32(R_WORKSIZE, WORK_BYTES / 4);
	WR32(R_WORKBASE, y->work_phys);
	WR32(R_PLAYCTRLBASE, y->table_phys);
}

static int
codec_ready(ymf_t *y)
{
	int i;

	for (i = 0; i < 10000; i++) {
		if (!(RD16(R_AC97STATADDR) & AC97_BUSY))
			return 0;
		IODelay(1);
	}
	return -1;
}

int
ymf_codec_write(ymf_t *y, int reg, unsigned int val)
{
	if (codec_ready(y))
		return -1;
	WR32(R_AC97CMD, ((unsigned int)reg << 16) | (val & 0xffff));
	return codec_ready(y);
}

int
ymf_codec_read(ymf_t *y, int reg)
{
	int i;

	if (codec_ready(y))
		return -1;
	WR16(R_AC97CMD + 2, AC97_READ | reg);
	if (codec_ready(y))
		return -1;
	if (y->slow_codec)
		for (i = 0; i < 600; i++)
			(void)RD16(R_AC97STATDATA);
	return RD16(R_AC97STATDATA);
}

/* Low pass filter values per sample rate, from yds.c. */
static const struct {
	unsigned int rate, lpfq, lpfk;
} lpf[] = {
	{  8000, 0x32020000, 0x18b20000 },
	{ 11025, 0x31770000, 0x20930000 },
	{ 16000, 0x31390000, 0x2b9a0000 },
	{ 22050, 0x31c90000, 0x35a10000 },
	{ 32000, 0x33d00000, 0x3eaa0000 },
	{ 48000, 0x40000000, 0x40000000 }
};

void
ymf_play(ymf_t *y, unsigned int ring, unsigned int frames,
    unsigned int period, unsigned int rate, int channels, int bits)
{
	unsigned int b[YMF_BANK_WORDS];
	unsigned int delta, q, k;
	int i, v, n;

	if (rate > 48000)
		rate = 48000;
	for (i = 0; i < 5 && rate > lpf[i].rate; i++)
		;
	q = lpf[i].lpfq;
	k = lpf[i].lpfk;
	if (rate == 44100) {
		q = 0x370a0000;
		k = 0x46460000;
	}
	/* source samples per 48 kHz output sample, 4.28 fixed point */
	delta = (rate * 65536 / 48000) << 12;

	y->table[0] = 0;
	for (v = 0; v < channels; v++) {
		for (i = 0; i < YMF_BANK_WORDS; i++)
			b[i] = 0;
		b[PB_FORMAT] = (bits == 8 ? FMT_8BIT : 0) |
		    (channels == 2 ? FMT_STEREO : 0) | (v ? FMT_RIGHT : 0);
		b[PB_BASE] = ring;
		b[PB_LOOPEND] = frames;
		b[PB_DELTAEND] = b[PB_DELTA] = delta;
		b[PB_LPFQ] = q;
		b[PB_LPFKEND] = b[PB_LPFK] = k;
		b[PB_EGGAINEND] = b[PB_EGGAIN] = UNITY;
		if (channels == 1 || v == 0)
			b[PB_LGAINEND] = b[PB_LGAIN] = UNITY;
		if (channels == 1 || v == 1)
			b[PB_RGAINEND] = b[PB_RGAIN] = UNITY;
		for (n = 0; n < 2; n++)
			for (i = 0; i < YMF_BANK_WORDS; i++)
				y->bank[v][n][i] = b[i];
	}

	y->period_frames = period;
	y->last_period = 0;
	y->running = 1;
	y->table[0] = channels;
	WR32(R_STATUS, STAT_INT);
	WR32(R_MODE, RD32(R_MODE) | MODE_ACTV | MODE_ACTV2);
}

void
ymf_stop(ymf_t *y)
{
	y->running = 0;
	y->table[0] = 0;
	WR32(R_MODE, RD32(R_MODE) & ~(MODE_ACTV | MODE_ACTV2));
	WR32(R_STATUS, STAT_INT);
}

void
ymf_set_volume(ymf_t *y, unsigned int left, unsigned int right)
{
	WR32(R_DACVOL, (left & 0x3fff) | ((right & 0x3fff) << 16));
}

/*
 * The controller interrupts once per 256-sample frame (5.33 ms at 48 kHz).
 * The IRQ line is shared, so touch nothing unless the chip raised it, and
 * wake the driver only when the play position entered another period.
 */
int
ymf_interrupt(ymf_t *y)
{
	unsigned int status, pos, period;
	int timer;

	status = RD32(R_STATUS);
	timer = RD16(R_INTFLAG) & 1;
	if (timer)			/* we never start the timer */
		WR16(R_INTFLAG, 1);
	if (!(status & (STAT_INT | STAT_TINT))) {
		if (!timer)
			y->foreign_irqs++;
		return 0;
	}
	WR32(R_STATUS, status & (STAT_INT | STAT_TINT));
	if (!(status & STAT_INT) || !y->running)
		return 0;
	y->frame_irqs++;
	pos = y->bank[0][RD32(R_CTRLSELECT) & 1][PB_START];
	WR32(R_MODE, RD32(R_MODE) | MODE_ACTV2);
	period = pos / y->period_frames;
	if (period == y->last_period)
		return 0;
	y->last_period = period;
	y->periods++;
	return 1;
}

void
ymf_shutdown(ymf_t *y)
{
	ymf_stop(y);
	ymf_set_volume(y, 0, 0);
	(void)disable_dsp(y);
}
