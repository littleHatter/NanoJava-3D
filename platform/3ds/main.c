#include <stdio.h>
#include <ctype.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#include "probe.h"
#include "game_config.h"
#include "../../src/vm/vm.h"

uint32_t platform_file_id(const char *name)
{
    uint32_t hash = UINT32_C(2166136261);
    while (*name)
        hash = (hash ^ (unsigned)tolower((unsigned char)*name++)) * UINT32_C(16777619);
    return hash;
}

int main(void)
{
    int stack_base;
    heap_set_stack_base(&stack_base);
    platform_init();
    char jar[512];
    CanvasSize canvas;
    const char *notice = NULL;
    while (platform_pick_jar(jar, sizeof jar, &canvas, notice)) {
        notice = NULL;
        const char *name = strrchr(jar, '/') + 1;
        game_config_load(name, jar);
        bool original = strcasecmp(name, "Dragon Crystal.jar") == 0;
        bool restored = strcasecmp(name, "Dragon Crystal II - Offline Restoration.jar") == 0;
        if (!platform_set_profile(original || restored, canvas)) {
            platform_end_game();
            notice = "Could not allocate the game display.";
            continue;
        }
        char rms[sizeof NANOJAVA_DIR + 32];
        if (original || restored)
            snprintf(rms, sizeof rms, NANOJAVA_DIR "%s", original ? "rms-original" : "rms-restored");
        else
            snprintf(rms, sizeof rms, NANOJAVA_DIR "rms-%08lx", (unsigned long)platform_file_id(name));
        platform_prepare_rms(rms);
        int status = run_midlet(jar);
        if (status != 0)
            notice = "Game stopped with an error. See probe.log.";
        platform_end_game();
    }
    platform_shutdown();
    return 0;
}
