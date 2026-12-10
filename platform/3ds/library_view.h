#ifndef NANOJAVA_LIBRARY_VIEW_H
#define NANOJAVA_LIBRARY_VIEW_H

#include "probe.h"

typedef struct {
    char title[128];
    CanvasSize automatic;
    int icon_w, icon_h;
    uint32_t *icon;
} JarPreview;

bool platform_parse_canvas(const char *text, CanvasSize *size);
void platform_load_preview(const char *path, const char *name, JarPreview *preview);

#endif
