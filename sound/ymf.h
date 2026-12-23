/*
 * Yamaha DS-1 family (YMF724/740/744/754) playback, hardware layer.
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
#ifndef _YMF_H_
#define _YMF_H_

/* dwords in one playback control bank */
#define YMF_BANK_WORDS	30

/* size of the low memory block for work area, tables and banks */
#define YMF_CTRL_BYTES	4096

typedef struct ymf {
	volatile unsigned char *mmio;
	int		is_1e;		/* DS-1E controller microcode */
	int		slow_codec;	/* early YMF744 */

	/* control memory, physically contiguous */
	unsigned int	*table;		/* number of voices, bank pointers */
	unsigned int	*bank[2][2];	/* [voice][bank] */
	unsigned int	work_phys, table_phys, bank_phys[2][2];

	/* current playback */
	volatile int	running;
	unsigned int	period_frames;
	unsigned int	last_period;

	/* counters, for the log */
	volatile unsigned int frame_irqs, periods, foreign_irqs;
} ymf_t;

/* Lay out the control memory: ctrl is YMF_CTRL_BYTES, 256-byte aligned. */
void ymf_setup_memory(ymf_t *y, void *ctrl, unsigned int ctrl_phys);
/* Upload the microcode; returns the number of words that read back wrong,
 * or -1 if the DSP does not stop. */
int ymf_load_microcode(ymf_t *y, int *words);
void ymf_start_dsp(ymf_t *y);
/* AC'97 codec; both return -1 on timeout. */
int ymf_codec_write(ymf_t *y, int reg, unsigned int val);
int ymf_codec_read(ymf_t *y, int reg);

/* Play the ring at ring_phys (ring_frames sample frames) for ever. */
void ymf_play(ymf_t *y, unsigned int ring_phys, unsigned int ring_frames,
    unsigned int period_frames, unsigned int rate, int channels, int bits);
/* Stop; the caller then waits at least two frames (11 ms). */
void ymf_stop(ymf_t *y);
/* Output volume, 0 (silent) to 0x3fff. */
void ymf_set_volume(ymf_t *y, unsigned int left, unsigned int right);
/* Interrupt time: 1 if a period of the ring has been consumed. */
int ymf_interrupt(ymf_t *y);
void ymf_shutdown(ymf_t *y);

#endif
