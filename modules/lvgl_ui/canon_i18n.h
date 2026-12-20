/* Small localization layer for the Canon-style LVGL menu.
 * English is the key and the fallback; Japanese is the first loaded table. */
#ifndef _canon_i18n_h_
#define _canon_i18n_h_

void canon_i18n_set_language(const char *language);
int canon_i18n_supported(const char *language);
const char *canon_i18n(const char *english);

#endif
