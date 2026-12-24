#ifndef AUDIO_AX_H
#define AUDIO_AX_H
#include <stdbool.h>
/* Wii U sound output for the shared mixer (call snd_init first). */
bool audio_ax_start(void);
void audio_ax_stop(void);
int audio_ax_rate(void);
#endif
