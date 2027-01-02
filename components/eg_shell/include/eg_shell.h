#pragma once
#include "eg_keyboard_render.h"
#ifdef EG_MANAGERS
#include "eg_managers.h"
#ifdef EG_INSPECTOR
#include "eg_inspector.h"
#endif
#endif

/* Owned by the UI task. Control availability is supplied by services. */
enum { SH_HOME, SH_FAVORITES, SH_STATUS, SH_TOOLS, SH_RECENT, SH_QUICK, SH_DETAIL, SH_OPTIONS, SH_MANAGE };
enum { SH_LIGHT, SH_WIFI, SH_BT, SH_GPS, SH_SD, SH_VOLUME, SH_ROTATE, SH_TIMEOUT,
       SH_PANEL, SH_NFC, SH_LORA, SH_POWER, SH_CONTROLS };
enum { SH_BASE, SH_CARD, SH_TEAL, SH_BLUE, SH_DIM, SH_DANGER, SH_CLOCK, SH_CAPTION };
enum { SH_BACK=1, SH_TOP, SH_DRAWER, SH_CONTROLS_OPEN, SH_HISTORY, SH_LAYOUT,
       SH_RUN, SH_PIN, SH_CLEAR, SH_SLEEP, SH_LOCK, SH_NEXT, SH_PREV, SH_OPEN,
       SH_CONTROL=32, SH_TOOL=64 };
#define SH_MAX_CELLS 18
typedef struct {
    eg_display_region_t box;
    char text[26];
    uint8_t action,style,scale;
} eg_shell_cell_t;
typedef struct {
#ifdef EG_MANAGERS
    eg_managers_t *manager;
#ifdef EG_INSPECTOR
    eg_inspector_t *inspector;
#endif
#endif
    int16_t value[SH_CONTROLS]; /* -1 unavailable */
    int16_t battery;
    bool charging,pressure;
    uint16_t writable,pending;
#ifdef EG_STUDIO_SHELL
    const char *panel_prompt;
    void (*takeover)(void);
#endif
    esp_err_t (*change)(void *,unsigned);
    void *context;
    uint8_t screens[3],screen_count,history_limit;
    uint16_t button,double_ms;
    uint64_t private_tools;
    bool wall_clock;
    uint16_t minutes;
} eg_shell_services_t;
typedef struct { uint8_t route,page; } eg_shell_route_t;
typedef struct {
    eg_ui_input_t *router;
    eg_keyboard_t *keyboard;
    eg_keyboard_modal_t *modal;
    eg_keyboard_render_t *keys;
    eg_shell_services_t *services;
    eg_shell_cell_t cells[SH_MAX_CELLS];
    eg_shell_route_t stack[5];
    uint64_t pins,now,click_due;
    uint32_t used[EG_TOOL_LIMIT],sequence,owned,dirty;
    uint16_t hits[EG_TOOL_LIMIT],w,h,x,y,start_x,start_y;
    uint8_t count,depth,route,page,pages,index,origin,contact,key,run_state,painting;
    bool list,sleeping,locked,failed,editing;
    char work[6],value[6];
#ifdef EG_MANAGERS
    char rename[12],name[12];
    bool naming;
    uint32_t revision;
    uint64_t last_input;
#endif
} eg_shell_t;
#ifdef EG_LOCK
bool eg_shell_private(eg_shell_t *);
void eg_shell_secure_stop(eg_shell_t *);
#endif
void eg_shell_init(eg_shell_t *,eg_ui_input_t *,eg_keyboard_t *,eg_keyboard_modal_t *,
                   eg_keyboard_render_t *,eg_shell_services_t *);
void eg_shell_update(eg_shell_t *,uint64_t now_us);
void eg_shell_refresh(eg_shell_t *);
void eg_shell_home(eg_shell_t *);
void eg_shell_display(eg_shell_t *,bool awake);
esp_err_t eg_shell_event(void *,uint16_t,const eg_input_event_t *);
esp_err_t eg_shell_packet(eg_shell_t *,eg_display_t *,void *,size_t,bool *);
uint32_t eg_shell_color(unsigned style,bool foreground);
