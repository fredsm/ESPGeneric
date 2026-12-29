#include "eg_console.h"
#include <string.h>

static const struct {
    const char *text;
    eg_console_command_t command;
} commands[] = {
    {"help", EG_CONSOLE_HELP}, {"status", EG_CONSOLE_STATUS},
    {"memory", EG_CONSOLE_MEMORY}, {"capabilities", EG_CONSOLE_CAPABILITIES},
    {"managers", EG_CONSOLE_MANAGERS}, {"resources", EG_CONSOLE_RESOURCES},
    {"config show", EG_CONSOLE_CONFIG_SHOW}, {"config boot normal", EG_CONSOLE_BOOT_NORMAL},
    {"config boot safe", EG_CONSOLE_BOOT_SAFE}, {"config report on", EG_CONSOLE_REPORT_ON},
    {"config report off", EG_CONSOLE_REPORT_OFF}, {"config save", EG_CONSOLE_SAVE},
    {"config discard", EG_CONSOLE_DISCARD}, {"exit", EG_CONSOLE_EXIT},
#ifdef EG_CONSOLE_MANAGEMENT
    {"manage list", EG_CONSOLE_MANAGE_LIST},
    {"manage capabilities", EG_CONSOLE_MANAGE_CAPABILITIES},
    {"manage health", EG_CONSOLE_MANAGE_HEALTH},
    {"manage diagnostics", EG_CONSOLE_MANAGE_DIAGNOSTICS},
    {"manage time", EG_CONSOLE_MANAGE_TIME},
    {"manage config", EG_CONSOLE_MANAGE_CONFIG},
#endif
#ifdef EG_CONSOLE_POWER_ENABLED
    {"power", EG_CONSOLE_POWER},
    {"config powersaving on", EG_CONSOLE_POWER_SAVING_ON},
    {"config powersaving off", EG_CONSOLE_POWER_SAVING_OFF},
#endif
#ifdef EG_CONSOLE_STORAGE
    {"storage", EG_CONSOLE_STORAGE_STATUS},
#endif
#ifdef EG_CONSOLE_CONNECTIVITY
    {"connections", EG_CONSOLE_CONNECTIONS},
#endif
};

eg_console_command_t eg_console_feed(eg_console_parser_t *p, uint8_t byte)
{
    if (byte == '\r' || byte == '\n') {
        eg_console_command_t result = EG_CONSOLE_NONE;
        if (p->discard) { p->line[0]=0; result = EG_CONSOLE_INVALID; }
        else if (p->length) {
            p->line[p->length] = '\0';
            result = EG_CONSOLE_INVALID;
            for (unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i)
                if (strcmp(p->line, commands[i].text) == 0) {
                    result = commands[i].command;
                    break;
                }
        }
        p->length = 0;
        p->discard = false;
        return result;
    }
    if (p->discard) return EG_CONSOLE_NONE;
    if (byte == 8 || byte == 127) {
        if (p->length) --p->length;
    } else if (byte < 32 || byte > 126 || p->length == EG_CONSOLE_LINE_SIZE - 1) {
        p->discard = true;
    } else p->line[p->length++] = (char)byte;
    return EG_CONSOLE_NONE;
}
