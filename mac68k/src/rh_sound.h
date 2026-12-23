/* rh_sound.h - a stream of 16 bit stereo sound at 44100 Hz, high byte first.
   GNU GPL, version 2 or later. */
/* DR2 only joins without silence pieces of 16 KB, two of them ahead */
#define RH_SOUND_BYTES 16384
#define RH_SOUND_BUFFERS 3
#ifdef __cplusplus
extern "C" {
#endif
int rh_sound_open(void);
int rh_sound_wants(void);		/* room for one more piece? */
void rh_sound_play(const void *data);	/* RH_SOUND_BYTES */
#ifdef __cplusplus
}
#endif
