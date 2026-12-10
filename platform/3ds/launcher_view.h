#ifndef NJ_LAUNCHER_VIEW_H
#define NJ_LAUNCHER_VIEW_H

#include "library_view.h"
#include "../../src/midp/gfx.h"

enum { LIST_ROWS = 13, LIST_TOP = 29, ROW_HEIGHT = 16, PANEL_X = 237 };
Surface *ui_bottom_begin(uint32_t color);
void ui_bottom_end(void);
void ui_rect(int x, int y, int w, int h, uint32_t color);
void ui_label(const char *text, int x, int y, int w, int size, uint32_t color, bool center);
void ui_menu_begin(const char *title, const JarPreview *preview);
void ui_menu_row(const char *left, const char *right, int y, int height, bool selected);

void launcher_draw(char *const *names, size_t count, size_t selected,
                   const JarPreview *preview, CanvasSize current, const char *message);

#endif
