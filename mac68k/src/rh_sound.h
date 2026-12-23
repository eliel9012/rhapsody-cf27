/* rh_sound.h - a stream of 16 bit stereo sound at 44100 Hz, high byte first.
   GNU GPL, version 2 or later. */
/* DR2 only joins without silence pieces of 16 KB, at least two of them ahead */
#define RH_SOUND_BYTES 16384
#define RH_SOUND_BUFFERS 6	/* one more than may wait */
#ifdef __cplusplus
extern "C" {
#endif
int rh_sound_open(void);
int rh_sound_wants(void);		/* room for one more piece? */
int rh_sound_low(void);			/* almost nothing left to hear? */
void rh_sound_play(const void *data);	/* RH_SOUND_BYTES */
#ifdef __cplusplus
}
#endif
