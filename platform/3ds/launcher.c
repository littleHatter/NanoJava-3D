#include <3ds/gfx.h>
#include <3ds/applets/swkbd.h>
#include <3ds/services/hid.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "probe.h"
#include "library_view.h"
#include "launcher_view.h"
#include "game_config.h"



static void settings_path(char *path, size_t size, const char *name)
{
    snprintf(path, size, NANOJAVA_CONFIG "display-%08lx.cfg",
             (unsigned long)platform_file_id(name));
}

static CanvasSize load_display(const char *name)
{
    char path[128], line[32];
    CanvasSize result = {0};
    settings_path(path, sizeof path, name);
    FILE *file = fopen(path, "r");
    if (!file) {
        snprintf(path, sizeof path, NANOJAVA_DIR "display-%08lx.cfg",
                 (unsigned long)platform_file_id(name));
        file = fopen(path, "r");
    }
    if (file) {
        if (fgets(line, sizeof line, file))
            platform_parse_canvas(line, &result);
        fclose(file);
    }
    return result;
}

static bool save_display(const char *name, CanvasSize value)
{
    char path[128];
    settings_path(path, sizeof path, name);
    FILE *file = fopen(path, "w");
    if (!file)
        return false;
    int written = value.width ? fprintf(file, "%dx%d\n", value.width, value.height)
                             : fputs("auto\n", file);
    return fclose(file) == 0 && written >= 0;
}

static bool enter_display(CanvasSize current, CanvasSize *result)
{
    SwkbdState keyboard;
    char text[16], initial[16];
    snprintf(initial, sizeof initial, "%dx%d", current.width, current.height);
    swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, 9);
    swkbdSetInitialText(&keyboard, initial);
    swkbdSetHintText(&keyboard, "Width x height (e.g. 176x208)");
    return swkbdInputText(&keyboard, text, sizeof text) == SWKBD_BUTTON_CONFIRM &&
           platform_parse_canvas(text, result);
}

static bool choose_display(CanvasSize current, const JarPreview *preview, CanvasSize *choice)
{
    static const CanvasSize presets[] = {
        {128,128}, {128,160}, {176,208}, {176,220}, {208,208}, {240,240},
        {240,320}, {240,400}, {240,432}, {320,240}, {320,480}, {352,416},
        {360,640}, {480,800}, {640,360},
    };
    enum { COUNT = sizeof presets / sizeof *presets, CUSTOM = COUNT + 1 };
    CanvasSize automatic = preview->automatic;
    int selected = current.width ? CUSTOM : 0, first = 0;
    for (int i = 0; i < COUNT; ++i)
        if (current.width == presets[i].width && current.height == presets[i].height)
            selected = i + 1;
    bool redraw = true;
    while (platform_running()) {
        if (redraw) {
            if (selected < CUSTOM) {
                if (selected < first) first = selected;
                if (selected >= first + LIST_ROWS) first = selected - LIST_ROWS + 1;
            }
            ui_menu_begin("Select a resolution:", preview);
            for (int i = first; i < first + LIST_ROWS && i <= COUNT; ++i) {
                char label[32];
                if (i)
                    snprintf(label, sizeof label, "%dx%d", presets[i - 1].width, presets[i - 1].height);
                else
                    snprintf(label, sizeof label, "Auto (%dx%d)", automatic.width, automatic.height);
                ui_menu_row(label, NULL, LIST_TOP + (i - first) * ROW_HEIGHT, ROW_HEIGHT, selected == i);
            }
            ui_rect(240, 118, 77, 49, selected == CUSTOM ? 0x314657 : 0x263448);
            ui_label("Custom", 241, 120, 75, 0, 0xffffff, true);
            ui_label("Resolution", 241, 136, 75, 0, 0xffffff, true);
            ui_label("X", 241, 151, 75, 0, 0xc5d1e2, true);
            ui_label("B Back", 239, 209, 80, 0, 0xd3dbea, false);
            ui_label("A Save", 239, 225, 80, 0, 0xffffff, false);
            ui_bottom_end();
            redraw = false;
        }
        gspWaitForVBlank();
        hidScanInput();
        u32 keys = hidKeysDown();
        if (keys & KEY_TOUCH) {
            touchPosition touch;
            hidTouchRead(&touch);
            if (touch.px < PANEL_X && touch.py >= LIST_TOP && touch.py < LIST_TOP + LIST_ROWS * ROW_HEIGHT) {
                int row = first + (touch.py - LIST_TOP) / ROW_HEIGHT;
                if (row <= COUNT) {
                    selected = row;
                    redraw = true;
                }
            } else if (touch.px >= PANEL_X && touch.py >= 118 && touch.py < 168) {
                keys |= KEY_X;
            } else if (touch.px >= PANEL_X && touch.py >= 209) {
                keys |= touch.py >= 225 ? KEY_A : KEY_B;
            }
        }
        if (keys & KEY_B)
            return false;
        if ((keys & KEY_X) || ((keys & KEY_A) && selected == CUSTOM)) {
            if (enter_display(current.width ? current : automatic, choice))
                return true;
            redraw = true;
        } else if (keys & KEY_A) {
            *choice = selected ? presets[selected - 1] : (CanvasSize){0};
            return true;
        }
        if (keys & (KEY_UP | KEY_DOWN)) {
            selected = keys & KEY_UP ? (selected ? selected - 1 : CUSTOM)
                                     : (selected == CUSTOM ? 0 : selected + 1);
            redraw = true;
        }
    }
    return false;
}

static int compare_names(const void *left, const void *right)
{
    const char *const *a = left;
    const char *const *b = right;
    return strcasecmp(strrchr(*a, '/') + 1, strrchr(*b, '/') + 1);
}

bool platform_pick_jar(char *path, size_t size, CanvasSize *canvas, const char *notice)
{
    static char last_game[512];
    char **names = NULL;
    size_t count = 0, capacity = 0;
    static const char *const folders[] = {NANOJAVA_GAMES, NANOJAVA_DIR};
    bool scan_failed = false;
    for (unsigned folder = 0; folder < sizeof folders / sizeof *folders; ++folder) {
        DIR *directory = opendir(folders[folder]);
        if (!directory) {
            scan_failed = true;
            continue;
        }
        struct dirent *entry;
        while ((entry = readdir(directory))) {
            size_t len = strlen(entry->d_name);
            struct stat info;
            if (len <= 4 || strcasecmp(entry->d_name + len - 4, ".jar") != 0 ||
                snprintf(path, size, "%s%s", folders[folder], entry->d_name) >= (int)size ||
                stat(path, &info) != 0 || !S_ISREG(info.st_mode))
                continue;
            if (folder != 0) {
                char preferred[512];
                snprintf(preferred, sizeof preferred, "%s%s", NANOJAVA_GAMES, entry->d_name);
                if (stat(preferred, &info) == 0 && S_ISREG(info.st_mode))
                    continue;
            }
            if (count == capacity) {
                size_t next_capacity = capacity ? capacity * 2 : 16;
                char **next = realloc(names, next_capacity * sizeof(*names));
                if (!next) {
                    scan_failed = true;
                    break;
                }
                names = next;
                capacity = next_capacity;
            }
            names[count] = strdup(path);
            if (!names[count]) {
                scan_failed = true;
                break;
            }
            ++count;
        }
        closedir(directory);
    }

    if (count > 1)
        qsort(names, count, sizeof(*names), compare_names);
    size_t selected = 0, preview_index = (size_t)-1;
    for (size_t i = 0; i < count; ++i) {
        if (!strcasecmp(names[i], last_game)) {
            selected = i;
            break;
        }
    }
    JarPreview preview = {0};
    CanvasSize saved = {0};
    const char *message = notice;
    bool repaint = true;
    bool launch = false;
    hidScanInput();
    while (platform_running()) {
        if (repaint) {
            if (count && selected != preview_index) {
                const char *filename = strrchr(names[selected], '/') + 1;
                platform_load_preview(names[selected], filename, &preview);
                saved = load_display(filename);
                preview_index = selected;
            }
            launcher_draw(names, count, selected, &preview,
                          saved.width ? saved : preview.automatic,
                          message ? message : scan_failed ? "Could not list all JARs." : NULL);
            repaint = false;
        }
        gspWaitForVBlank();
        hidScanInput();
        u32 keys = hidKeysDown();
        if (keys & KEY_B)
            break;
        if (count && (keys & KEY_TOUCH)) {
            touchPosition touch;
            hidTouchRead(&touch);
            if (touch.px >= PANEL_X) {
                if (touch.py >= 118 && touch.py < 167) keys |= KEY_X;
                if (touch.py >= 170 && touch.py < 223) keys |= KEY_Y;
            } else if (touch.py >= LIST_TOP && touch.py < LIST_TOP + LIST_ROWS * ROW_HEIGHT) {
                size_t tapped = selected / LIST_ROWS * LIST_ROWS + (touch.py - LIST_TOP) / ROW_HEIGHT;
                if (tapped < count) {
                    selected = tapped;
                    repaint = true;
                }
            }
        }
        if (count && (keys & KEY_Y)) {
            game_config_load(strrchr(names[selected], '/') + 1, names[selected]);
            game_config_menu();
            repaint = true;
            hidScanInput();
            continue;
        }
        if (count && (keys & KEY_A)) {
            *canvas = saved.width ? saved : preview.automatic;
            snprintf(path, size, "%s", names[selected]);
            snprintf(last_game, sizeof last_game, "%s", names[selected]);
            launch = true;
            break;
        }
        if (count && (keys & KEY_X)) {
            CanvasSize choice = {0};
            if (choose_display(saved, &preview, &choice)) {
                saved = choice;
                message = save_display(strrchr(names[selected], '/') + 1, saved) ? NULL : "Could not save resolution.";
            }
            repaint = true;
            hidScanInput();
        }
        if (count && (keys & (KEY_UP | KEY_DOWN))) {
            selected = keys & KEY_UP ? (selected ? selected - 1 : count - 1)
                                     : (selected + 1) % count;
            message = NULL;
            repaint = true;
        }
    }
    free(preview.icon);
    for (size_t i = 0; i < count; ++i)
        free(names[i]);
    free(names);
    return launch;
}
