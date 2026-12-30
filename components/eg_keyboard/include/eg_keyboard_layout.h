#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Geometry only. The caller reserves space for preview/parent controls and
 * supplies the remaining keyboard viewport in logical display pixels. No
 * display, input, session, allocation, rendering or hardware dependency. */
typedef struct { uint16_t x,y,width,height; } eg_keyboard_rect_t;
enum { EG_KEYBOARD_TOUCH=1u, EG_KEYBOARD_PHYSICAL=2u };
typedef enum {
    EG_KEYBOARD_LAYOUT_NONE=0, EG_KEYBOARD_LAYOUT_FULL_QWERTY,
    EG_KEYBOARD_LAYOUT_STANDARD_QWERTY, EG_KEYBOARD_LAYOUT_COMPACT_QWERTY,
    EG_KEYBOARD_LAYOUT_SPLIT_QWERTY, EG_KEYBOARD_LAYOUT_PAGED_QWERTY
} eg_keyboard_layout_kind_t;
typedef enum {
    EG_KEYBOARD_KEY_NONE=0, EG_KEYBOARD_KEY_CHARACTER, EG_KEYBOARD_KEY_CASE,
    EG_KEYBOARD_KEY_NUMERIC, EG_KEYBOARD_KEY_SYMBOLS, EG_KEYBOARD_KEY_BACKSPACE,
    EG_KEYBOARD_KEY_DELETE, EG_KEYBOARD_KEY_LEFT, EG_KEYBOARD_KEY_RIGHT,
    EG_KEYBOARD_KEY_SPACE, EG_KEYBOARD_KEY_ENTER, EG_KEYBOARD_KEY_CLEAR,
    EG_KEYBOARD_KEY_CANCEL, EG_KEYBOARD_KEY_MORE, EG_KEYBOARD_KEY_PAGE_NEXT,
    EG_KEYBOARD_KEY_PAGE_PREVIOUS, EG_KEYBOARD_KEY_ALPHABET
} eg_keyboard_key_action_t;

typedef enum {
    EG_KEYBOARD_MODE_ALPHABET=0, EG_KEYBOARD_MODE_NUMERIC,
    EG_KEYBOARD_MODE_SYMBOLS, EG_KEYBOARD_MODE_DIGITS_ONLY
} eg_keyboard_mode_t;

typedef struct {
    eg_keyboard_rect_t viewport;
    uint16_t max_width; /* zero: 640 px; never exceeds the viewport */
    uint8_t font_width,font_height; /* complete cell incl. glyph spacing */
    uint8_t input_methods; /* TOUCH and/or PHYSICAL */
    /* Zero uses defaults: touch 28x28, physical 10x10. The font still
     * constrains both sizes. Hybrid input uses the touch defaults. */
    uint8_t min_key_width,min_key_height;
} eg_keyboard_layout_request_t;

/* Caller-owned immutable result; no per-key array or retained request.
 * Treat fields as read-only; recompute after viewport/metrics change. */
typedef struct {
    eg_keyboard_rect_t region;
    uint8_t kind,font_width,font_height,min_key_width,min_key_height,margin,gap,padding;
} eg_keyboard_layout_t;

typedef struct {
    eg_keyboard_rect_t rect;
    uint8_t action,row,column,label_cells;
    char character; /* printable ASCII; alphabet definitions are lowercase */
} eg_keyboard_key_t;

/* Try full, standard, compact, split, then paged QWERTY.
 * ESP_ERR_NOT_SUPPORTED means even the smallest layout cannot fit;
 * never shrink below the requested target/label size or return partial keys.
 * Invalid requests return ESP_ERR_INVALID_ARG. On failure out is zeroed. */
esp_err_t eg_keyboard_layout_select(const eg_keyboard_layout_request_t *,eg_keyboard_layout_t *out);
/* Pages are caller-selected, never retained by geometry. Alphabet pages
 * precede the secondary edit pages. MORE switches group; PAGE_NEXT and
 * PAGE_PREVIOUS cycle within the group (session handling in 11M-11O).
 * Returns total pages, optionally first edit page (total if none).
 * Invalid layouts return zero and clear first_edit. */
uint8_t eg_keyboard_layout_pages(const eg_keyboard_layout_t *,uint8_t *first_edit);
uint8_t eg_keyboard_layout_page_count(const eg_keyboard_layout_t *,uint8_t page);
bool eg_keyboard_layout_page_at(const eg_keyboard_layout_t *,uint8_t page,uint8_t index,eg_keyboard_key_t *out);
bool eg_keyboard_layout_page_hit(const eg_keyboard_layout_t *,uint8_t page,uint16_t x,uint16_t y,uint8_t *index);
/* Alternate mode geometry uses the same selected viewport and minima.
 * Pages before first_edit contain data, remaining pages contain controls.
 * Digits-only geometry omits alphabet/symbol/space launchers. */
uint8_t eg_keyboard_mode_pages(const eg_keyboard_layout_t *,eg_keyboard_mode_t,uint8_t *first_edit);
uint8_t eg_keyboard_mode_page_count(const eg_keyboard_layout_t *,eg_keyboard_mode_t,uint8_t page);
bool eg_keyboard_mode_page_at(const eg_keyboard_layout_t *,eg_keyboard_mode_t,uint8_t page,uint8_t index,eg_keyboard_key_t *out);
bool eg_keyboard_mode_page_hit(const eg_keyboard_layout_t *,eg_keyboard_mode_t,uint8_t page,uint16_t x,uint16_t y,uint8_t *index);
/* Exact ASCII fallback label (maximum 5 cells plus NUL), suitable for
 * existing bitmap fonts. Distinct backward/forward deletion and cursor/
 * page navigation. Returns cells written, zero for invalid key. */
uint8_t eg_keyboard_key_label(const eg_keyboard_key_t *,bool uppercase,char out[6]);
/* Backward-compatible first-page helpers. */
uint8_t eg_keyboard_layout_count(const eg_keyboard_layout_t *);
/* Stable row-major indexes for a selected layout. Invalid lookup returns
 * false and zeroes out. Hit tests reject gaps/margins; same geometry as at. */
bool eg_keyboard_layout_at(const eg_keyboard_layout_t *,uint8_t index,eg_keyboard_key_t *out);
bool eg_keyboard_layout_hit(const eg_keyboard_layout_t *,uint16_t x,uint16_t y,uint8_t *index);

#ifdef __cplusplus
}
#endif
