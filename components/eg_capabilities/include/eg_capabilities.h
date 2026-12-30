#pragma once
#include "eg_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_CAP_HARDWARE_MASK ((uint32_t)(((EG_CAP_PSRAM << 1) - 1u) | EG_CAP_GPIO))
#define EG_CAP_DIAGNOSTICS (UINT32_C(1) << 11)
#define EG_CAP_DIAGNOSTIC_LOOPBACK (UINT32_C(1) << 12)
#define EG_CAP_SERIAL_CONSOLE (UINT32_C(1) << 13)
#define EG_CAP_STORAGE (UINT32_C(1) << 15)
#define EG_CAP_CONNECTIVITY (UINT32_C(1) << 16)
#define EG_CAP_NETWORK (UINT32_C(1) << 17)
#define EG_CAP_POWER (UINT32_C(1) << 18)
#define EG_CAP_BATTERY (UINT32_C(1) << 19)
#define EG_CAP_DISPLAY (UINT32_C(1) << 20)
#define EG_CAP_TOUCH (UINT32_C(1) << 21)
#define EG_CAP_INPUT (UINT32_C(1) << 22)
#define EG_CAP_TOOLS (UINT32_C(1) << 23)
#define EG_CAP_UI (UINT32_C(1) << 24)
#define EG_CAP_PERIPHERALS (UINT32_C(1) << 25)
#define EG_CAP_MANAGEMENT (UINT32_C(1) << 26)
#define EG_CAP_AUTOMATION (UINT32_C(1) << 27)
#define EG_CAP_OTA (UINT32_C(1) << 28)
#define EG_CAP_KEYBOARD (UINT32_C(1) << 29)
#define EG_CAP_SOFTWARE_MASK (EG_CAP_DIAGNOSTICS | EG_CAP_DIAGNOSTIC_LOOPBACK | EG_CAP_SERIAL_CONSOLE | EG_CAP_STORAGE | EG_CAP_CONNECTIVITY | EG_CAP_NETWORK | EG_CAP_POWER | EG_CAP_BATTERY | EG_CAP_DISPLAY | EG_CAP_TOUCH | EG_CAP_INPUT | EG_CAP_TOOLS | EG_CAP_UI | EG_CAP_PERIPHERALS | EG_CAP_MANAGEMENT | EG_CAP_AUTOMATION | EG_CAP_OTA | EG_CAP_KEYBOARD)
#define EG_CAP_KNOWN_MASK (EG_CAP_HARDWARE_MASK | EG_CAP_SOFTWARE_MASK)

typedef struct {
    uint32_t silicon, board, compiled, ready;
} eg_capabilities_t;

/* Board denotes declared/configured hardware, not physical discovery.
 * Software capabilities have no silicon or board bit.
 * Ready is explicitly reported by the owning manager. */
bool eg_capabilities_init(eg_capabilities_t *caps, uint32_t silicon,
                          uint32_t board, uint32_t compiled);
bool eg_capabilities_set_ready(eg_capabilities_t *caps, uint32_t mask, bool ready);

#ifdef __cplusplus
}
#endif
