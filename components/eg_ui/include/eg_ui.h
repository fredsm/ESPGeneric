#pragma once
#include "eg_tools.h"
#include "eg_display.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_UI_HISTORY_LIMIT 6
#define EG_UI_GRID_LIMIT 6

/* Logical screen dimensions, not physical inches, bus or pixel format.
 * Both requested axes zero = adaptive; otherwise 1..6 on each axis. */
typedef struct {
    uint16_t width, height;
    uint8_t columns, rows;
} eg_ui_grid_t;

bool eg_ui_grid_make(uint16_t width, uint16_t height, uint8_t columns,
                     uint8_t rows, eg_ui_grid_t *out);
bool eg_ui_grid_cell(const eg_ui_grid_t *grid, uint8_t index, eg_display_region_t *out);
/* Gaps, margins and coordinates outside the grid return false. */
bool eg_ui_grid_hit(const eg_ui_grid_t *grid, uint16_t x, uint16_t y, uint8_t *index);

typedef struct {
    eg_ui_grid_t grid;
    uint32_t revision; /* logical route/page/layout generation */
    uint16_t current; /* EG_TOOL_NONE = home/catalog */
    uint8_t page, pages, history_depth;
    bool available, display_active;
} eg_ui_status_t;

typedef struct {
    eg_tools_t *tools;
    const eg_display_t *display;
    uint32_t revision;
    uint16_t history[EG_UI_HISTORY_LIMIT];
    uint16_t current;
    uint8_t depth, page, columns, rows;
    bool initialized;
} eg_ui_t;

/* Single existing owner task. Registration does not start display/presentation,
 * claim resources, launch tools, allocate or schedule work. No provider is a
 * valid inert composition. UI readiness denotes configured logical navigation,
 * not an active display. All tools remain independently owned. */
esp_err_t eg_ui_init(eg_ui_t *ui, eg_tools_t *tools, const eg_display_t *display);
esp_err_t eg_ui_shutdown(eg_ui_t *ui);
esp_err_t eg_ui_status(const eg_ui_t *ui, eg_ui_status_t *out);
esp_err_t eg_ui_set_grid(eg_ui_t *ui, uint8_t columns, uint8_t rows);
esp_err_t eg_ui_set_page(eg_ui_t *ui, uint8_t page);
/* Borrowed immutable catalog descriptor, or NULL for an unused cell. */
const eg_tool_descriptor_t *eg_ui_item(const eg_ui_t *ui, uint8_t cell);
/* Open a logical tool view only; never execute, cancel or preempt a tool. */
esp_err_t eg_ui_open(eg_ui_t *ui, uint16_t id);
esp_err_t eg_ui_back(eg_ui_t *ui);
esp_err_t eg_ui_home(eg_ui_t *ui);
/* Explicit foreground invocation on an active display; same typed contract
 * and admission as every other frontend. Token is zero on rejection. */
esp_err_t eg_ui_launch(eg_ui_t *ui, const eg_tool_argument_t *arguments,
                       uint8_t count, uint64_t now, uint32_t *token);
bool eg_ui_current_run(const eg_ui_t *ui, eg_tool_status_t *out);

#ifdef __cplusplus
}
#endif
