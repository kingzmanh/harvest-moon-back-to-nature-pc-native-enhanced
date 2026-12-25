/* thunder.c: a real thunder (assets/thunder.wav, made by tools/thunder.py), near and far away */
#define THUNDER_LONG (44100 * 11)
float *thunder_read(void);                              /* the recording, THUNDER_LONG frames of two channels; 0 if it is missing */
void thunder_make(int which, const float *from, float *w);      /* which: 0..2 near, 3..5 far away */
