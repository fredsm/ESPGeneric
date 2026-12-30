#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef EG_CONSOLE_FIRMWARE_UPDATE
#define EG_CONSOLE_LINE_SIZE 256
#else
#define EG_CONSOLE_LINE_SIZE 64
#endif

typedef enum {
    EG_CONSOLE_NONE, EG_CONSOLE_INVALID, EG_CONSOLE_STARTED, EG_CONSOLE_STOPPED,
    EG_CONSOLE_HELP, EG_CONSOLE_STATUS, EG_CONSOLE_MEMORY, EG_CONSOLE_CAPABILITIES,
    EG_CONSOLE_MANAGERS, EG_CONSOLE_RESOURCES, EG_CONSOLE_CONFIG_SHOW,
    EG_CONSOLE_BOOT_NORMAL, EG_CONSOLE_BOOT_SAFE, EG_CONSOLE_REPORT_ON,
    EG_CONSOLE_REPORT_OFF, EG_CONSOLE_SAVE, EG_CONSOLE_DISCARD, EG_CONSOLE_EXIT, EG_CONSOLE_STORAGE_STATUS, EG_CONSOLE_CONNECTIONS,
    EG_CONSOLE_POWER, EG_CONSOLE_POWER_SAVING_ON, EG_CONSOLE_POWER_SAVING_OFF,
    EG_CONSOLE_MANAGE_LIST, EG_CONSOLE_MANAGE_CAPABILITIES, EG_CONSOLE_MANAGE_HEALTH,
    EG_CONSOLE_MANAGE_DIAGNOSTICS, EG_CONSOLE_MANAGE_TIME, EG_CONSOLE_MANAGE_CONFIG
} eg_console_command_t;

typedef struct {
    char line[EG_CONSOLE_LINE_SIZE];
    uint8_t length;
    bool discard;
} eg_console_parser_t;

/* Fixed line buffer; invalid/overlong lines are dropped through newline.
 * Zero-initialize before use. No heap or terminal escape processing. */
eg_console_command_t eg_console_feed(eg_console_parser_t *parser, uint8_t byte);
typedef void (*eg_console_handler_t)(eg_console_command_t command, void *context);
/* Blocks in the existing main task on the primary SDK console RX driver.
 * Returns on exit/error; installs no task and never changes pin routing. */
int32_t eg_console_run(eg_console_handler_t handler, void *context);

/* Optional cooperative variant; linked only by tool-console. A finite wait
 * is a timeout, not an RX failure. UINT32_MAX means indefinite. */
typedef struct {
    bool (*line)(char *line, void *context);
    uint32_t (*wait_ms)(void *context);
    int32_t (*close)(void *context);
    void *context;
#ifdef EG_CONSOLE_FIRMWARE_UPDATE
    const bool *stop_requested; /* explicit one-step update, checked after handled command */
#endif
} eg_console_hooks_t;
int32_t eg_console_run_cooperative(eg_console_handler_t handler, void *context,
                                   const eg_console_hooks_t *hooks);

#ifdef __cplusplus
}
#endif
