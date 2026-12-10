#include <3ds/gfx.h>
#include <3ds/services/gspgpu.h>
#include <stdio.h>
#include <string.h>

#include "launcher_view.h"
#include "../../src/midp/gfx.h"

static uint16_t pixels[400 * 240];
static Surface surface = {pixels, NULL, 400, 240};
static Clip clip = {0, 0, 400, 240};

void ui_rect(int x, int y, int w, int h, uint32_t color)
{
    gfx_fill_rect(&surface, &clip, x, y, w, h, gfx_pack(color));
}

void ui_label(const char *text, int x, int y, int w, int size, uint32_t color, bool center)
{
    uint16_t buffer[128];
    int n = 0, width = 0;
    while (*text && n < 125) {
        unsigned char ch = (unsigned char)*text++;
        if (ch < 32 || ch > 126)
            ch = '?';
        int next = font_char_width(size, 0, ch);
        if (width + next > w) {
            const int dots = 3 * font_char_width(size, 0, '.');
            while (n && width + dots > w)
                width -= font_char_width(size, 0, buffer[--n]);
            for (int dot = 0; dot < 3 && width < w; ++dot) {
                buffer[n++] = '.';
                width += font_char_width(size, 0, '.');
            }
            break;
        }
        width += next;
        buffer[n++] = ch;
    }
    Clip text_clip = {x, y, x + w, y + font_height(size)};
    font_draw(&surface, &text_clip, size, 0, buffer, n, center ? x + (w - width) / 2 : x,
              y, gfx_pack(color));
}

static void icon(const JarPreview *p, int x, int y, int box, bool reflection)
{
    if (!p->icon)
        return;
    const int longest = p->icon_w > p->icon_h ? p->icon_w : p->icon_h;
    int w = (p->icon_w * box + longest - 1) / longest;
    int h = (p->icon_h * box + longest - 1) / longest;
    x += (box - w) / 2;
    y += (box - h) / 2;
    const int available = 240 - y - h;
    const int reflected_rows = reflection && available > 0 ? (available < h ? available : h) : 0;
    const int fade_span = reflected_rows > 1 ? reflected_rows - 1 : 1;
    for (int dy = 0; dy < h + reflected_rows; ++dy) {
        const int depth = dy - h;
        int src_y = dy < h ? dy * p->icon_h / h
                           : p->icon_h - 1 - depth * p->icon_h / h;
        unsigned opacity = dy < h ? 255 : 64 - 64 * depth / fade_span;
        for (int dx = 0; dx < w; ++dx) {
            uint32_t argb = p->icon[src_y * p->icon_w + dx * p->icon_w / w];
            uint16_t *dst = &pixels[(y + dy) * surface.w + x + dx];
            *dst = gfx_blend(*dst, gfx_pack(argb), ((argb >> 24) * opacity + 127) / 255);
        }
    }
}

static void present(gfxScreen_t screen)
{
    uint8_t *fb = gfxGetFramebuffer(screen, GFX_LEFT, NULL, NULL);
    const bool rgb565 = gfxGetScreenFormat(screen) == GSP_RGB565_OES;
    const int bytes_per_pixel = rgb565 ? 2 : 3;
    for (int x = 0; x < surface.w; ++x)
        for (int y = 0; y < 240; ++y) {
            uint32_t rgb = gfx_unpack(pixels[y * surface.w + x]);
            uint8_t *dst = fb + (x * 240 + 239 - y) * bytes_per_pixel;
            if (rgb565) {
                uint16_t value = ((rgb >> 8) & 0xf800) |
                                 ((rgb >> 5) & 0x07e0) | ((rgb >> 3) & 0x001f);
                dst[0] = (uint8_t)value;
                dst[1] = (uint8_t)(value >> 8);
            } else {
                dst[0] = rgb;
                dst[1] = rgb >> 8;
                dst[2] = rgb >> 16;
            }
        }
    GSPGPU_FlushDataCache(fb, surface.w * 240 * bytes_per_pixel);
    gfxScreenSwapBuffers(screen, false);
}

Surface *ui_bottom_begin(uint32_t color)
{
    surface.w = clip.x2 = 320;
    ui_rect(0, 0, 320, 240, color);
    return &surface;
}

void ui_bottom_end(void)
{
    present(GFX_BOTTOM);
}

void ui_menu_begin(const char *title, const JarPreview *preview)
{
    ui_bottom_begin(0x111927);
    ui_label(title, 5, 4, 225, 2, 0xffffff, false);
    ui_rect(1, 27, 235, 212, 0x202b3d);
    ui_rect(237, 0, 83, 240, 0x0d1421);
    if (preview) {
        icon(preview, 239, 2, 80, false);
        ui_rect(240, 85, 77, 30, 0x233044);
        ui_label(preview->title, 242, 94, 73, 0, 0xc5d1e2, true);
    }
}

void ui_menu_row(const char *left, const char *right, int y, int height, bool selected)
{
    if (selected)
        ui_rect(2, y, 233, height, 0x314657);
    ui_label(left, 4, y + 1, right ? 60 : 226, 0, selected ? 0xffffff : 0xbbc5d4, false);
    if (right)
        ui_label(right, 69, y + 1, 161, 0, 0xd3dbea, false);
}

void launcher_draw(char *const *names, size_t count, size_t selected,
                   const JarPreview *preview, CanvasSize current, const char *message)
{
    surface.w = clip.x2 = 400;
    /* Dither sub-step intensity changes in the RGB555 drawing surface. */
    static const unsigned dither[2][2] = {{0, 4}, {6, 2}};
    for (int y = 0; y < 240; ++y) {
        unsigned shade = (unsigned)y * 27 / 239;
        for (int x = 0; x < 400; ++x)
            pixels[y * 400 + x] = gfx_pack(0x101725 + (shade + dither[y & 1][x & 1]) * 0x010101);
    }
    if (count) {
        icon(preview, 122, 20, 156, true);
        ui_label(preview->title, 16, 189, 368, 2, 0xffffff, true);
    }
    present(GFX_TOP);

    surface.w = clip.x2 = 320;
    ui_rect(0, 0, 320, 240, 0x111927);
    ui_label("Select a .JAR file", 5, 4, 225, 2, 0xffffff, false);
    ui_rect(1, 27, 235, 212, 0x202b3d);
    ui_rect(237, 0, 83, 240, 0x0d1421);
    size_t first = selected / LIST_ROWS * LIST_ROWS;
    for (size_t i = first; i < count && i < first + LIST_ROWS; ++i) {
        int y = LIST_TOP + (int)(i - first) * ROW_HEIGHT;
        if (i == selected)
            ui_rect(2, y, 225, ROW_HEIGHT, 0x314657);
        ui_label(strrchr(names[i], '/') + 1, 4, y + 1, 219, 0, i == selected ? 0xffffff : 0xbbc5d4, false);
    }
    if (count > LIST_ROWS) {
        int h = 208 * LIST_ROWS / count;
        if (h < 8) h = 8;
        ui_rect(228, 29, 6, 208, 0x141e2c);
        ui_rect(228, 29 + (int)((208 - h) * selected / (count - 1)), 6, h, 0x63748a);
    }
    if (count) {
        char resolution[24];
        snprintf(resolution, sizeof resolution, "%dx%d", current.width, current.height);
        icon(preview, 239, 2, 80, false);
        ui_rect(240, 85, 77, 30, 0x233044);
        ui_label(preview->title, 242, 94, 73, 0, 0xc5d1e2, true);
        ui_rect(240, 118, 77, 48, 0x263448);
        ui_label("Resolution", 242, 119, 73, 0, 0xf2f5fb, true);
        ui_label(resolution, 242, 135, 73, 0, 0xf2f5fb, true);
        ui_label("X  Change", 242, 151, 73, 0, 0xb8c6db, true);
        ui_rect(240, 170, 77, 52, 0x263448);
        ui_label("Game", 242, 173, 73, 0, 0xf2f5fb, true);
        ui_label("Config", 242, 189, 73, 0, 0xf2f5fb, true);
        ui_label("Y  Change", 242, 205, 73, 0, 0xb8c6db, true);
        ui_label("A  Start", 240, 225, 78, 0, 0xd3dbea, true);
    } else {
        ui_label("Copy JARs to NanoJavaM3G/Games/", 5, 36, 225, 0, 0xd3dbea, false);
    }
    if (message) {
        ui_rect(2, 222, 225, 16, 0x37222e);
        ui_label(message, 4, 223, 221, 0, 0xffd3d5, false);
    }
    present(GFX_BOTTOM);
    gspWaitForVBlank();
}
