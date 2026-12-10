#include <3ds/gfx.h>
#include <3ds/services/gspgpu.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "library_view.h"
#include "../../src/util/png.h"
#include "../../src/util/zip.h"

static void manifest_value(const char *text, const char *key, char *out, size_t cap)
{
    size_t key_len = strlen(key);
    while (*text && *text != '\r' && *text != '\n') {
        size_t len = strcspn(text, "\r\n");
        bool match = len > key_len && text[key_len] == ':' &&
                     strncasecmp(text, key, key_len) == 0;
        const char *value = text + (match ? key_len + 1 : 0);
        size_t used = 0;
        do {
            const char *end = text + len;
            if (match) {
                while (value < end && (*value == ' ' || *value == '\t'))
                    ++value;
                size_t part = (size_t)(end - value);
                if (part > cap - 1 - used)
                    part = cap - 1 - used;
                memcpy(out + used, value, part);
                used += part;
            }
            text = end;
            if (*text == '\r') ++text;
            if (*text == '\n') ++text;
            value = text + (*text == ' ');
            len = strcspn(text, "\r\n");
        } while (*text == ' ');
        if (match) {
            while (used && (out[used - 1] == ' ' || out[used - 1] == '\t'))
                --used;
            out[used] = 0;
            return;
        }
    }
    *out = 0;
}

static void icon_row(void *ctx, int y, int x, int step, const uint32_t *colors, int count)
{
    JarPreview *p = ctx;
    for (int i = 0; i < count; ++i)
        p->icon[y * p->icon_w + x + step * i] = colors[i];
}

bool platform_parse_canvas(const char *text, CanvasSize *size)
{
    int width = 0, height = 0;
    if (!text || strspn(text, "0123456789") > 4)
        return false;
    char end;
    if (sscanf(text, "%4d%*[xX,]%4d %c", &width, &height, &end) != 2 ||
        width < 32 || height < 32 || width > 1024 || height > 1024)
        return false;
    *size = (CanvasSize){width, height};
    return true;
}

void platform_load_preview(const char *path, const char *name, JarPreview *p)
{
    free(p->icon);
    *p = (JarPreview){.automatic = {240, 320}};
    snprintf(p->title, sizeof p->title, "%s", name);
    if (!strcasecmp(name, "Asphalt4_C3.jar") ||
        !strncasecmp(name, "Asphalt4-EliteRacing_s40v6-X2", sizeof "Asphalt4-EliteRacing_s40v6-X2" - 1))
        p->automatic = (CanvasSize){320, 240};
    Zip *jar = zip_open_file(path);
    if (!jar)
        return;
    uint32_t len;
    ZipEntry *entry = zip_find(jar, "META-INF/MANIFEST.MF");
    char *manifest = entry && entry->usize <= 65536 ? (char *)zip_read(jar, entry, &len) : NULL;
    if (manifest) {
        char title[128], icon[256], hint[64], midlet[512];
        manifest_value(manifest, "MIDlet-Name", title, sizeof title);
        manifest_value(manifest, "MIDlet-Icon", icon, sizeof icon);
        manifest_value(manifest, "Nokia-MIDlet-Original-Display-Size", hint, sizeof hint);
        platform_parse_canvas(hint, &p->automatic);
        if (!*icon || !*title) {
            manifest_value(manifest, "MIDlet-1", midlet, sizeof midlet);
            char *comma = strchr(midlet, ',');
            if (comma) {
                *comma++ = 0;
                if (!*title && *midlet)
                    snprintf(title, sizeof title, "%.127s", midlet);
                if (!*icon) {
                    char *end = strchr(comma, ',');
                    if (end) {
                        while (*comma == ' ') ++comma;
                        while (end > comma && end[-1] == ' ') --end;
                        snprintf(icon, sizeof icon, "%.*s", (int)(end - comma), comma);
                    }
                }
            }
        }
        if (*title)
            snprintf(p->title, sizeof p->title, "%s", title);
        entry = zip_find(jar, icon + (*icon == '/'));
        uint8_t *bytes = entry && entry->usize <= 512 * 1024 ? zip_read(jar, entry, &len) : NULL;
        PngInfo info;
        if (bytes && png_info(bytes, len, &info) &&
            info.width > 0 && info.height > 0 && info.width <= 256 && info.height <= 256) {
            p->icon_w = info.width;
            p->icon_h = info.height;
            p->icon = calloc((size_t)info.width * info.height, sizeof(*p->icon));
            if (p->icon && !png_decode(bytes, len, icon_row, p)) {
                free(p->icon);
                p->icon = NULL;
            }
        }
        free(bytes);
        free(manifest);
    }
    for (char *c = p->title; *c; ++c)
        if ((unsigned char)*c < 32 || *c == 127)
            *c = ' ';
    zip_close(jar);
}

