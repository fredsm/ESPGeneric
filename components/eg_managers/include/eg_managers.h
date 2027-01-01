#pragma once
#include "eg_addons.h"

/* Single owner. Values are persisted by scope. Keep package bytes outside layout data. */
enum { MG_LAYOUT, MG_POLICY, MG_KEYS, MG_PROFILES, MG_PACKAGE, MG_BUNDLES, MG_DISPLAY,
       MG_POWER, MG_COUNT, MG_EXPORT=MG_COUNT };
enum { MG_HIDE=1, MG_PIN=2 };
enum { MG_INSTALL, MG_ROLLBACK, MG_REMOVE };
#define MG_ENTRIES 16
#define MG_PROFILES_MAX 3
#define MG_CONTROLS 12
typedef struct { uint16_t id; uint8_t flags,reserved; } mg_entry_t;
typedef struct {
    mg_entry_t order[MG_ENTRIES];
    uint8_t screens[3],count,start,cols,rows,list,swap,reverse;
    uint8_t controls[MG_CONTROLS];
} mg_layout_t;
typedef struct { uint16_t disabled[EG_TOOL_LIMIT]; } mg_policy_t;
typedef struct { uint16_t double_ms; uint8_t short_action,large; } mg_keys_t;
typedef struct { char name[12]; mg_layout_t layout; } mg_profile_t;
typedef struct { mg_profile_t slot[MG_PROFILES_MAX]; } mg_profiles_t;
/* Signed display-only card. Header, numeric version, platform mask, handler, permissions, text. */
typedef struct { uint8_t magic[4],version,targets,handler,permissions; char text[24]; uint8_t signature[64]; } mg_card_t;
typedef struct { mg_card_t active,previous; } mg_package_t;
typedef struct { uint16_t timeout; uint8_t brightness,reserved; } mg_display_t;
typedef struct {
    mg_layout_t layout;
    mg_policy_t policy;
    mg_keys_t keys;
    mg_profiles_t profiles;
    mg_package_t package;
    uint32_t bundles;
    mg_display_t display;
    uint8_t saving;
} mg_state_t;
typedef struct {
    /* Return ESP_ERR_NOT_FOUND only for an absent record. Atomic replace on success. */
    esp_err_t (*store)(unsigned scope, bool write, void *data, size_t bytes);
    bool (*verify)(const mg_card_t *);
    bool (*candidate)(mg_card_t *);
    esp_err_t (*apply)(unsigned scope,const mg_state_t *);
    bool (*grant)(unsigned scope,size_t bytes);
    const char *board;
    uint8_t target;
} mg_adapter_t;
typedef struct {
    mg_state_t live,draft;
    mg_adapter_t io;
    eg_addons_t *addons;
    uint32_t revision,expected,blocked;
    uint8_t scope,view,filter,slot,confirm;
    uint16_t selected;
    bool editing,pressure,preview;
    const char *message;
    mg_card_t inspected;
} eg_managers_t;
void eg_managers_init(eg_managers_t *,eg_addons_t *,mg_adapter_t);
void eg_managers_begin(eg_managers_t *,unsigned);
void eg_managers_cancel(eg_managers_t *);
esp_err_t eg_managers_commit(eg_managers_t *,uint32_t expected,bool persist);
bool eg_managers_allowed(const eg_managers_t *,uint16_t);
bool eg_managers_toggle(eg_managers_t *,uint16_t);
bool eg_managers_disabled(const mg_policy_t *,uint16_t);
esp_err_t eg_managers_package(eg_managers_t *,unsigned);
esp_err_t eg_managers_inspect(eg_managers_t *);
esp_err_t eg_managers_transfer(eg_managers_t *,bool write);
void eg_managers_reset(eg_managers_t *);
mg_entry_t *eg_manager_entry(mg_layout_t *,uint16_t,bool);
bool eg_manager_valid_layout(const mg_layout_t *);
bool eg_manager_busy(const eg_managers_t *,uint16_t);
