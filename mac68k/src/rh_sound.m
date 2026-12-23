/*
 *  rh_sound.m - a stream of sound to the sound driver of Rhapsody DR2
 *
 *  NXPlayStream would be the natural way, but on a PC DR2 has nobody to
 *  answer it, and SNDStartPlaying() leaves some milliseconds of silence
 *  between two sounds.  So this talks to the driver as SoundKit does.
 *
 *  GNU General Public License, version 2 or later.
 */
#import <SoundKit/SoundKit.h>
#import <SoundKit/sounddriver.h>
#import <SoundKit/snddriver_client.h>
#include <mach/mach.h>
#include <mach/cthreads.h>
#include <stdio.h>
#include <string.h>
#include "rh_sound.h"

static port_t device, owner, stream, reply;
static char *buffers;
static int next;
static volatile int sent, done;		/* one written by each thread */

/* The only messages asked for say that a piece was played */
static any_t
listen(any_t arg)
{
	union { msg_header_t h; char room[1024]; } m;

	for (;;) {
		m.h.msg_size = sizeof(m);
		m.h.msg_local_port = reply;
		if (msg_receive(&m.h, MSG_OPTION_NONE, 0) == RCV_SUCCESS)
			done++;
	}
	return 0;
}

static int
bad(const char *what, int err)
{
	fprintf(stderr, "sound: %s: %d %s\n", what, err, SNDSoundError(err));
	stream = PORT_NULL;
	return 0;
}

int
rh_sound_open(void)
{
	int err, protocol = 0;

	if (stream != PORT_NULL)
		return 1;
	if (reply == PORT_NULL) {
		err = SNDAcquire(SND_ACCESS_OUT, 0, 0, 0, 0, 0, &device, &owner);
		if (err)
			return bad("no device", err);
		if (vm_allocate(task_self(), (vm_address_t *)&buffers,
		    RH_SOUND_BUFFERS * RH_SOUND_BYTES, 1) != 0 ||
		    port_allocate(task_self(), &reply) != 0)
			return bad("no memory", 0);
		cthread_detach(cthread_fork(listen, 0));
	}
	err = snddriver_stream_setup(device, owner,
	    SNDDRIVER_STREAM_TO_SNDOUT_44, RH_SOUND_BYTES / 4, 2, 48 * 1024, 64 * 1024, &protocol, &stream);
	if (err)
		return bad("stream", err);
	return 1;
}

int
rh_sound_wants(void)
{
	return stream != PORT_NULL && sent - done < RH_SOUND_BUFFERS - 1;
}

void
rh_sound_play(const void *data)
{
	char *b = buffers + next * RH_SOUND_BYTES;
	int err;

	if (stream == PORT_NULL)
		return;
	memcpy(b, data, RH_SOUND_BYTES);
	next = (next + 1) % RH_SOUND_BUFFERS;
	sent++;
	err = snddriver_stream_start_writing(stream, b, RH_SOUND_BYTES / 2, sent,
	    0, 0, 0, 1, 0, 0, 0, 0, reply);
	if (err) {
		done++;
		if (sent < 5)
			bad("write", err);
	}
}
