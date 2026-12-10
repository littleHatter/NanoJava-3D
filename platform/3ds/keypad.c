#include <stdlib.h>

#include "keypad.h"
#include "launcher_view.h"
#include "../../src/util/png.h"
#include "../../src/util/zip.h"

enum { W = 320, H = 240, HOLD_MS = 3000, ANIMATION_FRAME_MS = 17, TOGGLE_ART_Y = 152, TOGGLE_Y = 136, TOGGLE_W = 48, TOGGLE_H = 46 };
extern const unsigned char keypad_start[], keypad_end[];

typedef struct {
    const char *name;
    int x, y, w, h, code;
    uint32_t *pixels;
} Sprite;

enum {
    BACKGROUND, LEFT_SOFT, RIGHT_SOFT, UP, DOWN, LEFT, RIGHT, FIRE, CLEAR,
    ONE, TWO, THREE, FOUR, FIVE, SIX, SEVEN, EIGHT, NINE, STAR, ZERO, HASH,
    CONFIG, EXIT, SCALE, UNSCALE, PAN_UP, PAN_DOWN, COUNT3, COUNT2, COUNT1, SHOW_KEYS, HIDE_KEYS,
};

static Sprite sprites[] = {
    {"bottomlayer.png", 0, 0, 320, 240, 0},
    {"leftsoftkey.png", 0, 0, 116, 28, -6},
    {"rightsoftkey.png", 204, 0, 116, 28, -7},
    {"UP.png", 129, 4, 61, 15, -1},
    {"down.png", 129, 54, 61, 15, -2},
    {"left.png", 127, 6, 15, 61, -3},
    {"right.png", 177, 6, 15, 61, -4},
    {"centerkey.png", 143, 20, 33, 33, -5},
    {"clear.png", 243, 32, 76, 36, -8},
    {"numeric1.png", 58, 72, 66, 39, '1'},
    {"numeric2.png", 127, 72, 66, 39, '2'},
    {"numeric3.png", 196, 72, 66, 39, '3'},
    {"numeric4.png", 58, 114, 66, 39, '4'},
    {"numeric5.png", 127, 114, 66, 39, '5'},
    {"numeric6.png", 196, 114, 66, 39, '6'},
    {"numeric7.png", 58, 156, 66, 39, '7'},
    {"numeric8.png", 127, 156, 66, 39, '8'},
    {"numeric9.png", 196, 156, 66, 39, '9'},
    {"numericstar.png", 58, 198, 66, 39, '*'},
    {"numeric0.png", 127, 198, 66, 39, '0'},
    {"numerichash.png", 196, 198, 66, 39, '#'},
    {"Gameconfig.png", 271, 203, 48, 36, PAD_CONFIG},
    {"holdtoexit.png", 0, 198, 42, 42, PAD_EXIT},
    {"changetoscaled.png", 271, 140, 48, 45, PAD_SCALE},
    {"Changetounscaled.png", 271, 140, 48, 45, PAD_SCALE},
    {"ScrollUPscaled.png", 271, 123, 48, 16, PAD_PAN_UP},
    {"ScrollDOWNscaled.png", 271, 186, 48, 14, PAD_PAN_DOWN},
    {"3.png", 16, 182, 9, 14, 0},
    {"2.png", 15, 182, 10, 14, 0},
    {"1.png", 15, 182, 8, 14, 0},
    {"Showkeypad.png", 0, TOGGLE_ART_Y, TOGGLE_W, TOGGLE_H, 0},
    {"hidekeypad.png", 0, TOGGLE_ART_Y, TOGGLE_W, TOGGLE_H, 0},
};

static int active, released, last_offset, last_count;
static bool dirty, scaled_mode, loaded, hidden;
static int64_t pressed_at, released_at;

static void decode_row(void *ctx, int y, int x, int step, const uint32_t *argb, int n)
{
    Sprite *s = ctx;
    if (y < s->y || y >= s->y + s->h)
        return;
    uint32_t *row = s->pixels + (y - s->y) * s->w;
    for (int i = 0; i < n; ++i, x += step)
        if (x >= s->x && x < s->x + s->w)
            row[x - s->x] = argb[i];
}

static void load_sprites(void)
{
    Zip *zip = zip_open_mem(keypad_start, (uint32_t)(keypad_end - keypad_start));
    if (!zip)
        return;
    for (unsigned i = 0; i < sizeof sprites / sizeof *sprites; ++i) {
        Sprite *s = &sprites[i];
        uint32_t len;
        uint8_t *png = zip_read_name(zip, s->name, &len);
        if (!png)
            continue;
        s->pixels = calloc((size_t)s->w * s->h, sizeof(*s->pixels));
        if (s->pixels && !png_decode(png, len, decode_row, s)) {
            free(s->pixels);
            s->pixels = NULL;
        }
        free(png);
    }
    zip_close(zip);
    loaded = true;
}

void keypad_reset(void)
{
    if (!loaded)
        load_sprites();
    hidden = false;
    keypad_resume();
}

void keypad_resume(void)
{
    active = released = -1;
    last_offset = last_count = 0;
    dirty = true;
}

static bool appears(int i, bool scaled)
{
    if (i == SCALE) return !scaled;
    if (i == UNSCALE) return scaled;
    if (i == PAN_UP || i == PAN_DOWN) return !scaled;
    return !hidden || i < LEFT_SOFT || i > HASH;
}

static int hit(int x, int y)
{
    for (int i = LEFT_SOFT; i <= PAN_DOWN; ++i) {
        const Sprite *s = &sprites[i];
        if (!appears(i, scaled_mode) || !s->pixels || x < s->x || y < s->y ||
            x >= s->x + s->w || y >= s->y + s->h)
            continue;
        if (s->pixels[(y - s->y) * s->w + x - s->x] >> 24)
            return i;
    }
    return -1;
}

int keypad_update(bool touch_held, bool touch_down, int x, int y, int64_t now)
{
    if (touch_down && x >= 0 && x < TOGGLE_W && y >= TOGGLE_Y && y < TOGGLE_Y + TOGGLE_H) {
        hidden = !hidden;
        active = released = -1;
        dirty = true;
        return 0;
    }
    if (touch_down) {
        active = hit(x, y);
        released = -1;
        pressed_at = now;
        dirty = true;
        if (active >= CONFIG && active != EXIT)
            return sprites[active].code;
    }
    if (active >= 0 && (!touch_held || (active == EXIT && hit(x, y) != EXIT))) {
        released = active;
        active = -1;
        released_at = now;
        dirty = true;
    }
    return active == EXIT && now - pressed_at >= HOLD_MS ? PAD_EXIT : 0;
}

int keypad_phone_key(void)
{
    return active >= LEFT_SOFT && active <= HASH ? sprites[active].code : 0;
}

static void draw_sprite(Surface *surface, const Sprite *s, int offset)
{
    if (!s->pixels)
        return;
    for (int y = 0; y < s->h && y + s->y + offset < H; ++y) {
        uint16_t *row = surface->px + (y + s->y + offset) * W + s->x;
        for (int x = 0; x < s->w; ++x) {
            uint32_t color = s->pixels[y * s->w + x];
            row[x] = gfx_blend(row[x], gfx_pack(color), color >> 24);
        }
    }
}

void keypad_draw_if_needed(bool scaled, int64_t now)
{
    int offset = released >= 0 && now - released_at < ANIMATION_FRAME_MS ? 1 : 0;
    int count = active == EXIT && now - pressed_at < HOLD_MS
                ? 3 - (int)((now - pressed_at) / 1000) : 0;
    if (!dirty && offset == last_offset && count == last_count && scaled == scaled_mode)
        return;

    Surface *surface = ui_bottom_begin(0x080d17);
    for (int i = BACKGROUND; i <= PAN_DOWN; ++i)
        if (appears(i, scaled))
            draw_sprite(surface, &sprites[i], i == active ? 2 : i == released ? offset : 0);
    draw_sprite(surface, &sprites[hidden ? SHOW_KEYS : HIDE_KEYS], TOGGLE_Y - TOGGLE_ART_Y);
    if (count)
        draw_sprite(surface, &sprites[COUNT3 + 3 - count], 0);
    ui_bottom_end();
    dirty = false;
    last_count = count;
    last_offset = offset;
    scaled_mode = scaled;
}
