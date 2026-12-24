#ifndef SOUND_H
#define SOUND_H
#include <stdint.h>
/* Sound for the consoles without the Wii's ASND (Wii U, 3DS, Switch): a software mixer that the
 * console's audio thread pulls interleaved stereo from. It plays the Little Alchemy 2 audio pack
 * (Ogg Vorbis, decoded with Tremor; music streamed from the card and picked like the original) or,
 * without the pack, short synthesized effects. Built with SND_NO_PACK (the DS) only the synthesized
 * effects exist, through snd_synth. */

/* packdir: the folder with sfx/ and music/, or NULL. rate: the output rate. Returns how many of the
 * pack's effects loaded. */
int snd_init(const char *packdir, int rate);
/* frames of interleaved stereo; from the audio thread */
void snd_render(int16_t *out, int frames);
void snd_play(int id);                 /* an SFX_ effect */
void snd_set(int music, int effects);  /* each switched on or off */
void snd_shutdown(void);
int snd_music_playing(void);           /* a track is streaming right now (for the harnesses) */
long snd_frames_rendered(void);
int snd_has_music(void);               /* the pack's music was found */
int snd_pack_effects(void);            /* how many of the pack's effects loaded */

/* A built-in effect as mono 16-bit PCM at `rate`: malloc'd, *frames long. */
int16_t *snd_synth(int id, int rate, int *frames);
#endif
