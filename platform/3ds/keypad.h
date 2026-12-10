#ifndef NJ_KEYPAD_H
#define NJ_KEYPAD_H

#include "probe.h"

enum { PAD_CONFIG = 256, PAD_EXIT, PAD_SCALE, PAD_PAN_UP, PAD_PAN_DOWN };

void keypad_reset(void);
void keypad_resume(void);
int keypad_update(bool touch_held, bool touch_down, int x, int y, int64_t now);
void keypad_draw_if_needed(bool scaled, int64_t now);
int keypad_phone_key(void);

#endif
