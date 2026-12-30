#pragma once
#include "eg_ui.h"
#include "eg_render.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_UI_RENDER_SCRATCH 512u
#define EG_UI_RENDER_PACKET_LIMIT 16u
#define EG_UI_RENDER_NO_FOCUS UINT8_MAX
typedef struct {
    eg_ui_t *ui;
    eg_display_t *display;
    uint64_t dirty;
    uint32_t revision,ready,token,result,policy;
    esp_err_t error,cleanup;
    uint16_t x,y;
    uint8_t focus,region,state,result_type;
    bool valid,actions,action_ready;
#ifdef EG_RENDER_KEYBOARD
    uint16_t argument_tool; /* explicitly admitted caller-owned argument UI */
#endif
} eg_ui_render_t;
/* Optional renderer, caller-owned context/scratch. No hardware activation,
 * allocations or scheduling. Invalidate explicitly on every new display
 * session; an observed inactive display also invalidates the next frame.
 * Focus is a Home cell or NO_FOCUS. Step writes at most budget packets,
 * capped at PACKET_LIMIT, and returns whether more work remains. */
esp_err_t eg_ui_render_init(eg_ui_render_t *,eg_ui_t *,eg_display_t *);
void eg_ui_render_invalidate(eg_ui_render_t *);
#ifdef EG_RENDER_KEYBOARD
/* Owner opts one typed tool into the action control, after checking that
 * its argument editor can be presented. Zero disables typed actions. */
void eg_ui_render_argument_action(eg_ui_render_t *,uint16_t tool);
#endif
/* Optional explicit Run control. Never launches by itself.
 * Returns the fully painted, still eligible action rectangle only. */
void eg_ui_render_actions(eg_ui_render_t *,bool enabled);
bool eg_ui_render_run_control(const eg_ui_render_t *,eg_display_region_t *);
esp_err_t eg_ui_render_step(eg_ui_render_t *,uint8_t focus,uint8_t budget,
    void *scratch,size_t capacity,bool *pending);
#ifdef __cplusplus
}
#endif
