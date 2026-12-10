#ifndef NANOJAVA_3DS_PROBE_H
#define NANOJAVA_3DS_PROBE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NANOJAVA_DIR "sdmc:/3ds/NanoJavaM3G/"
#define NANOJAVA_GAMES NANOJAVA_DIR "Games/"
#define NANOJAVA_CONFIG NANOJAVA_DIR "Config/"

void platform_init(void);
typedef struct {
    int width, height;
} CanvasSize;

uint32_t platform_file_id(const char *name);
bool platform_pick_jar(char *path, size_t size, CanvasSize *canvas, const char *notice);
bool platform_set_profile(bool dragon_crystal, CanvasSize canvas);
void platform_shutdown(void);
void platform_end_game(void);
unsigned platform_game_heap(void);
void platform_audio_init(bool bypass_soundfont);
void platform_audio_shutdown(void);
void platform_audio_pause(bool paused);
void platform_present_pending(void);
void platform_prepare_rms(const char *directory);
bool platform_running(void);
void m3g_gpu_open(void);
void m3g_gpu_close(void);
int run_midlet(const char *jar_path);

#endif
