/* Generated from the VIDEO MENU React prototype (video-ui/prototype).
 * C labels/values are the prototype's mock state, not live camera state.
 * Do not hand-edit; regenerate with the data generator when the design changes. */
#ifndef CANON_MENU_DATA_H
#define CANON_MENU_DATA_H

#include <stdint.h>

enum
{
    CANON_KIND_TOGGLE = 0,
    CANON_KIND_CHOICE = 1,
    CANON_KIND_ACTION = 2,
    CANON_KIND_INFO = 3,
    CANON_KIND_STEPPER = 4,
};

typedef struct
{
    const char *label;
    const char *detail;
    uint8_t locked;
} canon_option_t;

typedef struct
{
    const char *id;
    const char *label;
    const char *help;
    uint16_t value_id;
    uint16_t option_start;
    uint16_t option_count;
    uint16_t show_if;          /* value id; 0xffff = always visible */
    uint8_t kind;
} canon_row_t;

typedef struct
{
    const char *label;
    uint16_t row_start;
    uint16_t row_count;
} canon_page_t;

typedef struct
{
    const char *title;
    uint16_t page_start;
    uint8_t page_count;
} canon_tab_t;

#define CANON_TAB_COUNT 7
#define CANON_PAGE_COUNT 14
#define CANON_ROW_COUNT 73
#define CANON_OPTION_COUNT 224
#define CANON_VALUE_COUNT 81

extern const canon_option_t canon_options[CANON_OPTION_COUNT];
extern const canon_row_t canon_rows[CANON_ROW_COUNT];
extern const canon_page_t canon_pages[CANON_PAGE_COUNT];
extern const canon_tab_t canon_tabs[CANON_TAB_COUNT];
extern const char *const canon_value_initial[CANON_VALUE_COUNT];

#endif
