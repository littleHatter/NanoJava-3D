#include <3ds/gfx.h>
#include <3ds/services/hid.h>
#include <stdio.h>
#include <strings.h>
#include <string.h>
#include "launcher_view.h"

#include "game_config.h"
#include "../../src/vm/vm.h"

const uint32_t game_key_masks[GAME_KEY_COUNT] = {
    KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_A, KEY_B,
    KEY_X, KEY_Y, KEY_L, KEY_R, KEY_START, KEY_SELECT, KEY_ZL, KEY_ZR,
};

static const char *const button_names[] = {
    "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L", "R", "Start", "Select", "ZL", "ZR",
};

static const struct {
    int code;
    const char *label;
} assignments[] = {
    {0, "---"}, {-1, "Up"}, {-2, "Down"}, {-3, "Left"}, {-4, "Right"},
    {-5, "Fire"}, {-6, "Left softkey"}, {-7, "Right softkey"}, {-8, "Clear"},
    {'0', "Numeric key 0"}, {'1', "Numeric key 1"}, {'2', "Numeric key 2"}, {'3', "Numeric key 3"}, {'4', "Numeric key 4"}, {'5', "Numeric key 5"},
    {'6', "Numeric key 6"}, {'7', "Numeric key 7"}, {'8', "Numeric key 8"}, {'9', "Numeric key 9"}, {'*', "Star key"}, {'#', "Hash key"},
};

enum { ASSIGNMENTS = sizeof assignments / sizeof *assignments };
static int mapping[GAME_KEY_COUNT];
static unsigned gain, sfx_gain;
static bool dragon, gpu_enabled;
static char config_path[96];
static JarPreview preview;

static int assignment_index(int code)
{
    for (int i = 0; i < ASSIGNMENTS; ++i)
        if (assignments[i].code == code)
            return i;
    return 0;
}

static void defaults(void)
{
    const int generic[] = {-1,-2,-3,-4,-5,-7,'5','0','*','#',-6,0,0,0};
    const int crystal[] = {-1,-2,-3,-4,-5,-6,-7,'0',-7,'#',-6,'9',0,0};
    for (int i = 0; i < GAME_KEY_COUNT; ++i)
        mapping[i] = assignment_index((dragon ? crystal : generic)[i]);
    gain = sfx_gain = 100;
    gpu_enabled = false;
}

void game_config_load(const char *name, const char *path)
{
    platform_load_preview(path, name, &preview);
    dragon = !strcasecmp(name, "Dragon Crystal.jar") ||
             !strcasecmp(name, "Dragon Crystal II - Offline Restoration.jar");
    defaults();
    snprintf(config_path, sizeof config_path, NANOJAVA_CONFIG "controls-%08lx.cfg",
             (unsigned long)platform_file_id(name));
    FILE *file = fopen(config_path, "r");
    unsigned level;
    if (!file) {
        char legacy[96];
        snprintf(legacy, sizeof legacy, NANOJAVA_DIR "controls-%08lx.cfg",
                 (unsigned long)platform_file_id(name));
        file = fopen(legacy, "r");
    }
    if (file) {
        if (fscanf(file, "%u", &level) == 1 && level <= 300)
            gain = level;
        for (int i = 0; i < GAME_KEY_COUNT; ++i) {
            int code;
            if (fscanf(file, "%d", &code) == 1)
                mapping[i] = assignment_index(code);
        }
        if (fscanf(file, "%u", &level) == 1 && level <= 300)
            sfx_gain = level;
        if (fscanf(file, "%u", &level) == 1)
            gpu_enabled = level == 1;
        fclose(file);
    }
    platform_set_gain(gain, sfx_gain);
}

bool game_config_gpu_enabled(void)
{
    return gpu_enabled;
}

int game_config_key(unsigned button)
{
    return assignments[mapping[button]].code;
}

static bool save_config(void)
{
    FILE *file = fopen(config_path, "w");
    if (!file)
        return false;
    fprintf(file, "%u\n", gain);
    for (int i = 0; i < GAME_KEY_COUNT; ++i)
        fprintf(file, "%d\n", game_config_key(i));
    fprintf(file, "%u\n%u\n", sfx_gain, (unsigned)gpu_enabled);
    bool ok = !ferror(file);
    return fclose(file) == 0 && ok;
}

static void draw_gain(const char *label, int y, unsigned level, bool selected)
{
    char value[12];
    ui_rect(1, y - 1, 234, 16, selected ? 0x314657 : 0x263448);
    ui_label(label, 4, y, 60, 0, 0xd3dbea, false);
    ui_rect(67, y, 164, 14, 0x0d1421);
    ui_rect(67, y, (int)(164 * level / 300), 14, 0x61788a);
    snprintf(value, sizeof value, "%u%%", level);
    ui_label(value, 189, y, 42, 0, 0xffffff, true);
}

void game_config_menu(void)
{
    static const int order[] = {4, 5, 6, 7, 8, 9, 12, 13, 10, 11, 0, 1, 2, 3};
    enum { VISIBLE = 10, HEIGHT = 16, TOP = 29, VOLUME_ROW = GAME_KEY_COUNT, SFX_ROW, ROW_COUNT, GAIN_TOP = 202 };
    int saved_mapping[GAME_KEY_COUNT];
    memcpy(saved_mapping, mapping, sizeof mapping);
    unsigned saved_gain = gain, saved_sfx = sfx_gain;
    bool saved_gpu = gpu_enabled;
    int row = 0, first = 0;
    bool redraw = true, commit = false;
    while (platform_running()) {
        if (redraw) {
            if (row < VOLUME_ROW) {
                if (row < first) first = row;
                if (row >= first + VISIBLE) first = row - VISIBLE + 1;
            }
            ui_menu_begin("Button mapping:", &preview);
            for (int i = 0; i < VISIBLE; ++i) {
                int button = order[first + i];
                ui_menu_row(button_names[button], assignments[mapping[button]].label,
                            TOP + i * HEIGHT, HEIGHT, first + i == row);
            }
            ui_rect(1, 195, 234, 44, 0x263448);
            draw_gain("Volume", GAIN_TOP, gain, row == VOLUME_ROW);
            draw_gain("SFX", GAIN_TOP + 16, sfx_gain, row == SFX_ROW);
            ui_label("Y GPU Mode", 239, 119, 61, 0, 0xd3dbea, false);
            ui_rect(300, 117, 17, 17, 0x61788a);
            ui_rect(301, 118, 15, 15, 0x0d1421);
            if (gpu_enabled)
                ui_label("X", 305, 118, 10, 0, 0xffffff, false);
            ui_label("X Defaults", 239, 173, 80, 0, 0xd3dbea, false);
            ui_label("B Back", 239, 209, 80, 0, 0xd3dbea, false);
            ui_label("A Save", 239, 225, 80, 0, 0xffffff, false);
            ui_bottom_end();
            redraw = false;
        }
        gspWaitForVBlank();
        hidScanInput();
        uint32_t keys = hidKeysDown();
        if (keys & KEY_TOUCH) {
            touchPosition touch;
            hidTouchRead(&touch);
            if (touch.px < PANEL_X && touch.py >= TOP && touch.py < TOP + HEIGHT * VISIBLE) {
                row = first + (touch.py - TOP) / HEIGHT;
                redraw = true;
            } else if (touch.px < PANEL_X && touch.py >= 195) {
                row = touch.py >= GAIN_TOP + 16 ? SFX_ROW : VOLUME_ROW;
                if (touch.px >= 67) {
                    unsigned pos = touch.px > 231 ? 164 : touch.px - 67;
                    unsigned *level = row == SFX_ROW ? &sfx_gain : &gain;
                    *level = 10 * ((pos * 30 + 82) / 164);
                }
                redraw = true;
            } else if (touch.px >= PANEL_X && touch.py >= 116 && touch.py < 138) {
                keys |= KEY_Y;
            } else if (touch.px >= PANEL_X && touch.py >= 209) {
                keys |= touch.py >= 225 ? KEY_A : KEY_B;
            }
        }
        if (keys & KEY_B)
            break;
        if (keys & KEY_A) {
            commit = true;
            break;
        }
        if (keys & KEY_Y) {
            gpu_enabled = !gpu_enabled;
            redraw = true;
        }
        if (keys & (KEY_UP | KEY_DOWN)) {
            row = (row + (keys & KEY_UP ? ROW_COUNT - 1 : 1)) % ROW_COUNT;
            redraw = true;
        }
        if (keys & (KEY_LEFT | KEY_RIGHT | KEY_X)) {
            if (keys & KEY_X) {
                defaults();
            } else {
                bool increase = (keys & KEY_RIGHT) != 0;
                if (row < VOLUME_ROW) {
                    int button = order[row];
                    mapping[button] = (mapping[button] + (increase ? 1 : ASSIGNMENTS - 1)) % ASSIGNMENTS;
                } else {
                    unsigned *level = row == SFX_ROW ? &sfx_gain : &gain;
                    if (increase)
                        *level = *level > 290 ? 300 : *level + 10;
                    else
                        *level = *level < 10 ? 0 : *level - 10;
                }
            }
            redraw = true;
        }
    }
    if (!commit || !save_config()) {
        memcpy(mapping, saved_mapping, sizeof mapping);
        gain = saved_gain;
        sfx_gain = saved_sfx;
        gpu_enabled = saved_gpu;
        if (commit)
            nj_log("Could not save game settings.");
    }
    platform_set_gain(gain, sfx_gain);
}
