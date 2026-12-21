/*
 * Canon-style video-only settings menu (LVGL first camera preview).
 *
 * The layout and mock values come from the VIDEO MENU React prototype.
 * This is a presentation/interaction test surface; it does not yet read
 * or write the camera's real ML settings.
 */
#ifndef _canon_menu_h_
#define _canon_menu_h_

#include "lvgl.h"
#include <menu.h>

void canon_menu_build(lv_obj_t *screen);
int canon_menu_is_active(const struct menu_view_state *state);
void canon_menu_enter_home(void);
void canon_menu_set_visible(int visible);
void canon_menu_close(void);
void canon_menu_redraw(const struct menu_view_state *state);
int canon_menu_key(enum menu_renderer_key key);

#endif
