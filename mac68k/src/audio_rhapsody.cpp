/*
 *  audio_rhapsody.cpp - sound output for the Mac on Rhapsody DR2
 *
 *  GNU General Public License, version 2 or later.
 */
#include "sysdeps.h"
#include "cpu_emulation.h"
#include "main.h"
#include "prefs.h"
#include "user_strings.h"
#include "audio.h"
#include "audio_defs.h"
#include "rh_sound.h"

static const uint32 rates[] = {22050, 44100};
static int rate_now, size_now, channels_now;	/* as chosen by the Mac */
static bool muted;
static uint32 volume = 0x01000100;

static bool open_audio(void)
{
	AudioStatus.sample_rate = audio_sample_rates[rate_now];
	AudioStatus.sample_size = audio_sample_sizes[size_now];
	AudioStatus.channels = audio_channel_counts[channels_now];
	audio_frames_per_block = RH_SOUND_BYTES / (rate_now ? 4 : 8);	/* 93 ms */
	audio_open = rh_sound_open() != 0;
	return audio_open;
}

void AudioInit(void)
{
	AudioStatus.mixer = 0;
	AudioStatus.num_sources = 0;
	audio_component_flags = cmpWantsRegisterMessage | kStereoOut | k16BitOut;
	/* The first is the default: the slower rate is half the work of mixing */
	for (int i = 0; i < 2; i++)
		audio_sample_rates.push_back(rates[i] << 16);
	audio_sample_sizes.push_back(16);
	audio_channel_counts.push_back(1);
	audio_channel_counts.push_back(2);
	channels_now = 1;
	AudioStatus.sample_rate = audio_sample_rates[0];
	AudioStatus.sample_size = 16;
	AudioStatus.channels = 2;
	if (!PrefsFindBool("nosound"))
		open_audio();
}

void AudioExit(void) {}
void audio_enter_stream(void) {}
void audio_exit_stream(void) {}

/* The driver joins only whole pieces, but the Mac may bring less than one: what
   there is waits here for the rest */
static uint8 out[2 * RH_SOUND_BYTES];
static volatile int filled;

/* Asked by the 60 Hz thread */
bool audio_wants(void)
{
	return audio_open && ((AudioStatus.num_sources && rh_sound_wants()) || (filled && rh_sound_low()));
}

/* The rest did not come in time */
static void flush(void)
{
	if (filled && rh_sound_low()) {
		memset(out + filled, 0, RH_SOUND_BYTES - filled);
		filled = 0;
		rh_sound_play(out);
	}
}

void AudioInterrupt(void)
{
	M68kRegisters r;

	if (!audio_open || AudioStatus.mixer == 0) {
		WriteMacInt32(audio_data + adatStreamInfo, 0);
		filled = 0;
		return;
	}
	if (AudioStatus.num_sources == 0) {
		flush();
		return;
	}
	memset(&r, 0, sizeof(r));
	r.a[0] = audio_data + adatStreamInfo;
	r.a[1] = AudioStatus.mixer;
	Execute68k(audio_data + adatGetSourceData, &r);

	uint32 info = ReadMacInt32(audio_data + adatStreamInfo);
	if (info == 0) {
		flush();
		return;
	}
	uint32 n = ReadMacInt32(info + scd_sampleCount);
	if (n == 0) {
		flush();
		return;
	}
	if (n > (uint32)audio_frames_per_block)
		n = audio_frames_per_block;
	uint8 *p = Mac2HostAddr(ReadMacInt32(info + scd_buffer)), *o = out + filled;
	bool stereo = AudioStatus.channels == 2, twice = rate_now == 0;
	/* Volumes are 8.8 fixed point, left in the low half */
	int left = muted ? 0 : volume & 0xffff, right = muted ? 0 : volume >> 16;
	for (; n > 0; n--) {
		int a = (int16)(p[0] << 8 | p[1]), b = a;
		if (stereo) {
			p += 2;
			b = (int16)(p[0] << 8 | p[1]);
		}
		p += 2;
		if (left < 256)
			a = a * left / 256;
		if (right < 256)
			b = b * right / 256;
		o[0] = a >> 8;
		o[1] = a;
		o[2] = b >> 8;
		o[3] = b;
		o += 4;
		if (twice) {
			memcpy(o, o - 4, 4);
			o += 4;
		}
	}
	int have = o - out;
	if (have >= RH_SOUND_BYTES) {
		rh_sound_play(out);
		have -= RH_SOUND_BYTES;
		memmove(out, out + RH_SOUND_BYTES, have);
	}
	filled = have;		/* asked again at the next tick */
}

bool audio_set_sample_rate(int i) { rate_now = i; return open_audio(); }
bool audio_set_sample_size(int i) { size_now = i; return open_audio(); }
bool audio_set_channels(int i) { channels_now = i; return open_audio(); }

bool audio_get_main_mute(void) { return muted; }
uint32 audio_get_main_volume(void) { return volume; }
bool audio_get_speaker_mute(void) { return muted; }
uint32 audio_get_speaker_volume(void) { return volume; }
void audio_set_main_mute(bool m) { muted = m; }
void audio_set_main_volume(uint32 v) { volume = v; }
void audio_set_speaker_mute(bool m) { muted = m; }
void audio_set_speaker_volume(uint32 v) { volume = v; }
