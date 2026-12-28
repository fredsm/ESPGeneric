#pragma once
#include "eg_display.h"
#include "eg_touch.h"
#include "eg_power.h"
#include "eg_presentation_config.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Explicit, synchronous, optional. Start must leave the lamp OFF.
 * Stop releases resources only after OFF and is safe after partial start. */
typedef struct {
    esp_err_t (*start)(void *);
    esp_err_t (*set)(void *, uint8_t percent);
    esp_err_t (*stop)(void *);
    void *context;
} eg_backlight_provider_t;
typedef enum { EG_PRESENTATION_IDLE, EG_PRESENTATION_DARK, EG_PRESENTATION_VISIBLE,
    EG_PRESENTATION_FAULT, EG_PRESENTATION_STOPPED } eg_presentation_state_t;
typedef struct {
    eg_display_t *display;
    eg_touch_t *touch;
    eg_power_t *power;
    const eg_backlight_provider_t *lamp;
    esp_err_t error, cleanup_error;
    eg_presentation_config_t settings;
    uint8_t owner, state, applied;
    bool initialized, busy, held, lamp_open;
} eg_presentation_t;
typedef struct {
    eg_presentation_config_t settings;
    esp_err_t error, cleanup_error;
    uint8_t state, applied;
    bool backlight_available, sleep_blocked, redraw_required;
} eg_presentation_status_t;
/* Owner task only. No boot start, task, timer, framebuffer or implicit saving.
 * The owner ID is exclusive to this coordinator. Display is required; touch
 * and lamp may be unbound. Do not independently start/stop managed providers.
 * Before suspend, cancel any gesture producer and drain pending input/work.
 * On resume redraw the entire panel BEFORE reveal; no touch wake is implied.
 * A peer failure is reported by status immediately; no implicit fault recovery.
 * Applied brightness is the last successful setting, not hardware readback. */
esp_err_t eg_presentation_init(eg_presentation_t *, eg_display_t *, eg_touch_t *,
    eg_power_t *, unsigned owner, const eg_backlight_provider_t *, eg_presentation_config_t);
esp_err_t eg_presentation_resume(eg_presentation_t *);
esp_err_t eg_presentation_reveal(eg_presentation_t *);
esp_err_t eg_presentation_configure(eg_presentation_t *, eg_presentation_config_t);
esp_err_t eg_presentation_suspend(eg_presentation_t *);
/* Caller supplies a quiescent boundary after gesture cancellation as needed.
 * Uses existing Power Manager idle age; only Saving, not Performance.
 * No automatic restoration after wake or policy change. */
esp_err_t eg_presentation_idle_step(eg_presentation_t *, bool work_drained);
bool eg_presentation_sleep_quiescent(const eg_presentation_t *);
esp_err_t eg_presentation_status(const eg_presentation_t *, eg_presentation_status_t *);
esp_err_t eg_presentation_shutdown(eg_presentation_t *);
#ifdef __cplusplus
}
#endif
