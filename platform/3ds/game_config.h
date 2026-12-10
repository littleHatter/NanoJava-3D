#ifndef NJ_GAME_CONFIG_H
#define NJ_GAME_CONFIG_H

#include "probe.h"

enum { GAME_KEY_COUNT = 14 };
extern const uint32_t game_key_masks[GAME_KEY_COUNT];
void game_config_load(const char *name, const char *path);
void game_config_menu(void);
bool game_config_gpu_enabled(void);
int game_config_key(unsigned button);
void platform_set_gain(unsigned master, unsigned sfx);

#endif
