#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"
#include "eg_keyboard_layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Layout-independent printable ASCII editor. One active session on the UI
 * owner task; no ISR, event-dispatch or validation callback mutations.
 * Workspace and destination must be distinct, caller-owned, and live until
 * close/shutdown. Both capacities must cover maximum + 1 bytes. The initial
 * bytes may reside in destination, but must not overlap workspace. No other
 * caller data may alias the session object, buffers or output arguments. */
typedef esp_err_t (*eg_keyboard_validate_t)(void *context,const char *text,uint16_t length);

typedef struct {
    char *workspace,*destination;
    size_t workspace_capacity,destination_capacity;
    const char *initial;
    size_t initial_length;
    eg_keyboard_validate_t validate;
    void *context;
    uint16_t maximum;
    bool allow_empty,sensitive;
    /* Zero/default is alphabet. NUMERIC or SYMBOLS start in that mode;
     * DIGITS_ONLY restricts initial text and all insertions to 0-9. */
    uint8_t initial_mode;
} eg_keyboard_request_t;

/* Borrowed read-only text for trusted owner-task presentation only, valid
 * until the next mutation. Sensitive text must never be logged or exposed
 * by diagnostics. Masking/reveal belongs to the future presentation layer. */
typedef struct {
    const char *text;
    uint16_t length,cursor,maximum;
    bool sensitive;
} eg_keyboard_view_t;

typedef struct {
    eg_capabilities_t *caps;
    const eg_event_bus_t *events;
    char *workspace,*destination;
    eg_keyboard_validate_t validate;
    void *context;
    uint32_t serial;
    uint16_t length,cursor,maximum;
    bool active,busy,allow_empty,sensitive;
    uint8_t mode_state,page; /* private packed mode/case/return page */
} eg_keyboard_t;

typedef struct {
    uint8_t mode,page,pages,first_edit;
    bool uppercase;
} eg_keyboard_mode_view_t;

/* Zero-initialized singleton owned by the UI lifecycle. No provider or
 * display activation. An inert UI can initialize without keyboard readiness.
 * Shutdown cancels any live session and preserves the boot-local token
 * sequence, even if the UI capability has subsequently been lost. */
esp_err_t eg_keyboard_init(eg_keyboard_t *,eg_capabilities_t *,const eg_event_bus_t *);
esp_err_t eg_keyboard_shutdown(eg_keyboard_t *);
bool eg_keyboard_active(const eg_keyboard_t *);

/* On any rejected open, the destination and workspace remain untouched,
 * and token is zero. No implicit initial-value truncation or replacement.
 * Tokens never wrap or transfer to another session. */
esp_err_t eg_keyboard_open(eg_keyboard_t *,const eg_keyboard_request_t *,uint32_t *token);
esp_err_t eg_keyboard_view(const eg_keyboard_t *,uint32_t token,eg_keyboard_view_t *);
esp_err_t eg_keyboard_insert(eg_keyboard_t *,uint32_t token,char character);
esp_err_t eg_keyboard_cursor(eg_keyboard_t *,uint32_t token,uint16_t position);
esp_err_t eg_keyboard_backspace(eg_keyboard_t *,uint32_t token);
esp_err_t eg_keyboard_delete(eg_keyboard_t *,uint32_t token);
esp_err_t eg_keyboard_clear(eg_keyboard_t *,uint32_t token);
/* Semantic presentation/action layer on the same owner task. The caller
 * supplies its selected immutable geometry. Read the mode view for the
 * current page, then use mode_page_count/at/hit and key_label. Activation
 * resolves an index against the current mode/page (no arbitrary action or
 * character injection). Recompute focus after any layout/page change.
 * Reset page on viewport changes; retain mode and case. No input provider,
 * auto-repeat, focus or renderer is owned by this layer. */
esp_err_t eg_keyboard_mode_view(const eg_keyboard_t *,uint32_t token,const eg_keyboard_layout_t *,eg_keyboard_mode_view_t *);
esp_err_t eg_keyboard_mode_reset_page(eg_keyboard_t *,uint32_t token);
esp_err_t eg_keyboard_activate(eg_keyboard_t *,uint32_t token,const eg_keyboard_layout_t *,uint8_t index);
/* Confirmation copies the validated NUL-terminated value to destination and
 * closes. A validation failure leaves the session and destination intact;
 * the validator must be nonblocking and read-only. Cancel never writes the
 * destination. Every terminal path securely clears maximum + 1 workspace
 * bytes, including sensitive text, without owning an additional buffer. */
esp_err_t eg_keyboard_confirm(eg_keyboard_t *,uint32_t token);
esp_err_t eg_keyboard_cancel(eg_keyboard_t *,uint32_t token);

#ifdef __cplusplus
}
#endif
