#pragma once
#include "eg_tools.h"
#include "eg_console.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_tools_t *tools;
    eg_event_bus_t *events;
    uint64_t (*now)(void);
    uint32_t owned[2];
} eg_tool_console_t;
/* Mutates only the already bounded console line. Owner task only. */
bool eg_tool_console_line(char *line, void *context);
uint32_t eg_tool_console_wait(void *context);
int32_t eg_tool_console_close(void *context);

#ifdef __cplusplus
}
#endif
