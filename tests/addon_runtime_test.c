#include <assert.h>
#include <string.h>
#include "eg_reference_tools.h"
#include "eg_addon_console.h"
#include "eg_ui_render.h"
#include "eg_memory.h"
#include "nvs.h"
#include "nvs_flash.h"
static uint8_t blob[EG_TOOL_PREFS_WIRE_SIZE],staged[EG_TOOL_PREFS_WIRE_SIZE];
static size_t len;
static unsigned writes,commits;
static bool initialized,opened,writable,fail_commit;
esp_err_t nvs_flash_init_partition(const char *p){assert(!strcmp(p,"eg_config") && !initialized);initialized=true;return ESP_OK;}
esp_err_t nvs_flash_deinit_partition(const char *p){assert(!strcmp(p,"eg_config") && initialized && !opened);initialized=false;return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,nvs_open_mode_t mode,nvs_handle_t *h)
{assert(initialized && !opened && !strcmp(p,"eg_config") && !strcmp(ns,"core"));opened=true;writable=mode==NVS_READWRITE;*h=1;return ESP_OK;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *size)
{assert(h==1 && opened && !writable && !strcmp(key,"toolprefs"));if(!len)return ESP_ERR_NVS_NOT_FOUND;
 if(*size<len)return ESP_ERR_NVS_INVALID_LENGTH;
 memcpy(out,blob,len);*size=len;return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *v,size_t size)
{assert(h==1 && opened && writable && !strcmp(key,"toolprefs") && size==sizeof(staged));memcpy(staged,v,size);++writes;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1 && opened && writable);++commits;if(fail_commit)return ESP_FAIL;memcpy(blob,staged,sizeof(blob));len=sizeof(blob);return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1 && opened);opened=false;}
void eg_memory_snapshot(eg_memory_info_t *out){*out=(eg_memory_info_t){.internal.free=12345};}
static esp_err_t lease(void *ctx,uint8_t owner){(void)ctx;(void)owner;return ESP_OK;}
static bool enabled(void *ctx,uint16_t id){return eg_addons_tool_enabled(ctx,id);}
static esp_err_t panel_start(void *c){(void)c;return ESP_OK;}
static esp_err_t panel_stop(void *c){(void)c;return ESP_OK;}
static unsigned packets;
static esp_err_t panel_write(void *c,const eg_display_region_t *r,const void *data,size_t n)
{(void)c;(void)r;(void)data;assert(n<=EG_UI_RENDER_SCRATCH);++packets;return ESP_OK;}
static void draw(eg_ui_render_t *r)
{
    uint8_t scratch[EG_UI_RENDER_SCRATCH];bool pending=true;unsigned limit=0;
    while(pending){assert(!eg_ui_render_step(r,EG_UI_RENDER_NO_FOCUS,16,scratch,sizeof(scratch),&pending));assert(++limit<1000);}
}
static void persistence(void)
{
    eg_tool_prefs_state_t state;
    const eg_config_state_t core={.value={0,1,0},.status=EG_CONFIG_DEFAULTS};
    eg_tool_prefs_load(&state);assert(state.status==EG_CONFIG_DEFAULTS && !state.value.disabled_addons && !writes);
    assert(eg_tool_prefs_save(&state,&core,state.value)==EG_SAVE_UNCHANGED && !writes);
    eg_tool_prefs_t v={.disabled_addons=UINT32_C(0x80000002),.columns=4,.rows=3};
    assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_OK && writes==1 && commits==1);
    const uint8_t expected[]={'E','T',1,12,2,0,0,128,4,3,0,0};
    assert(!memcmp(expected,blob,sizeof(blob)));
    eg_tool_prefs_load(&state);assert(state.status==EG_CONFIG_LOADED && state.value.disabled_addons==v.disabled_addons && state.value.columns==4);
    assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_UNCHANGED && writes==1);
    v.columns=0;assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_INVALID);
    v.columns=4;blob[2]=2;eg_tool_prefs_load(&state);assert(state.status==EG_CONFIG_UNSUPPORTED);
    assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_BLOCKED && writes==1 && blob[2]==2);
    blob[2]=1;blob[11]=1;eg_tool_prefs_load(&state);assert(state.status==EG_CONFIG_INVALID);
    assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_BLOCKED && writes==1);
    blob[11]=0;eg_tool_prefs_load(&state);fail_commit=true;v.rows=5;
    assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_IO && state.status==EG_CONFIG_UNAVAILABLE && state.value.rows==3);
    assert(!initialized && !opened);fail_commit=false;
    assert(eg_tool_prefs_save(&state,&core,v)==EG_SAVE_BLOCKED);
    eg_tool_prefs_load(&state);assert(state.value.rows==3);
}
static void runtime(void)
{
    eg_addons_t addons={0};eg_tools_t tools={0};eg_tool_slot_t bg={0};
    eg_tool_prefs_t prefs={.disabled_addons=UINT32_C(0x80000000)};
    eg_tool_prefs_state_t saved={.value=prefs,.status=EG_CONFIG_DEFAULTS};
    const eg_config_state_t core={.value={0,1,0},.status=EG_CONFIG_DEFAULTS};
    eg_capabilities_t caps;eg_event_bus_t events;eg_events_init(&events);
    size_t count,groups;const eg_tool_descriptor_t *catalog=eg_reference_tools(&count);
    const eg_addon_descriptor_t *group=eg_reference_addons(&groups);
    assert(count==3 && groups==2);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_UI|EG_CAP_DISPLAY));
    assert(eg_tools_init(&tools,catalog,count,&caps));
    eg_addon_descriptor_t duplicate[]={group[0],group[0]};
    assert(eg_addons_init(&addons,&tools,&prefs,duplicate,2)==ESP_ERR_INVALID_ARG);
    duplicate[1].id=31;
    assert(eg_addons_init(&addons,&tools,&prefs,duplicate,2)==ESP_ERR_INVALID_ARG);
    assert(!eg_addons_init(&addons,&tools,&prefs,group,groups));
    const eg_tool_binding_t binding={.admit=lease,.retire=lease,.context=&addons,.events=&events,.background=&bg,
        .foreground_owner=16,.background_owner=17,.enabled=enabled,.policy_revision=&prefs.disabled_addons};
    assert(!eg_tools_bind(&tools,&binding));
    assert(eg_addons_count(&addons)==2 && eg_addons_at(&addons,0)==group);
    assert(eg_addons_set_enabled(&addons,31,false)==ESP_ERR_NOT_FOUND);
    assert(!eg_addons_set_enabled(&addons,0,false));
    assert(prefs.disabled_addons==UINT32_C(0x80000001));
    assert(eg_tools_availability(&tools,EG_REF_UPTIME)==EG_TOOL_DISABLED);
    uint32_t token=55;eg_tool_status_t status;
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=EG_REF_UPTIME},1000000,&token)==ESP_ERR_INVALID_STATE && !token);
    assert(!eg_addons_set_enabled(&addons,0,true) && prefs.disabled_addons==UINT32_C(0x80000000));
    assert(!eg_tools_invoke(&tools,&(eg_tool_request_t){.id=EG_REF_UPTIME},2000000,&token));
    assert(eg_tools_query(&tools,token,&status) && status.result.value==2 && status.state==EG_TOOL_COMPLETED);
    assert(!eg_tools_invoke(&tools,&(eg_tool_request_t){.id=EG_REF_FREE_HEAP},2000000,&token));
    assert(eg_tools_query(&tools,token,&status) && status.result.value==12345);
    eg_tool_argument_t arg={.type=EG_TOOL_VALUE_U32,.value.number=25};
    eg_tool_request_t req={.id=EG_REF_WAIT,.arguments=&arg,.argument_count=1,.background=true};
    assert(!eg_tools_invoke(&tools,&req,2000000,&token));
    assert(eg_addons_set_enabled(&addons,1,false)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_next_due(&tools)==2025000 && !eg_tools_quiescent(&tools));
    assert(!eg_tools_pump(&tools,2024999) && eg_tools_query(&tools,token,&status) && status.state==EG_TOOL_RUNNING);
    assert(!eg_tools_pump(&tools,2025000) && eg_tools_query(&tools,token,&status) && status.state==EG_TOOL_COMPLETED);
    assert(!eg_addons_set_enabled(&addons,1,false));
    assert(eg_tools_invoke(&tools,&req,2025001,&token)==ESP_ERR_INVALID_STATE && !token);
    assert(!eg_addons_set_enabled(&addons,1,true));
    arg.value.number=60001;assert(eg_tools_invoke(&tools,&req,2025001,&token)==ESP_ERR_INVALID_ARG && token);
    assert(eg_tools_quiescent(&tools));
    events.dispatching=true;assert(eg_addons_set_enabled(&addons,0,false)==ESP_ERR_INVALID_STATE);events.dispatching=false;
    assert(!eg_addon_console_line("tools",&addons,&saved,&core));
    assert(eg_addon_console_line("prefs show grid 4 4",&addons,&saved,&core) && !prefs.columns);
    assert(eg_addon_console_line("prefs grid 4 3",&addons,&saved,&core) && prefs.columns==4 && prefs.rows==3);
    assert(eg_addon_console_line("prefs grid 0 3",&addons,&saved,&core) && prefs.columns==4);
    assert(eg_addon_console_line("addon disable 4294967296",&addons,&saved,&core) && eg_addons_enabled(&addons,0));
    assert(eg_addon_console_line("addon disable 0",&addons,&saved,&core) && !eg_addons_enabled(&addons,0));
    assert(eg_addon_console_line("prefs save",&addons,&saved,&core) && saved.value.disabled_addons==prefs.disabled_addons);
    assert(!eg_addons_set_enabled(&addons,0,true));

    eg_display_t display={0};eg_ui_t ui={0};eg_ui_render_t renderer={0};
    const eg_display_provider_t panel={.start=panel_start,.stop=panel_stop,.write=panel_write,.info={80,160,EG_DISPLAY_RGB565}};
    assert(!eg_display_init(&display,&panel,&caps,&events) && !eg_ui_init(&ui,&tools,&display));
    assert(!eg_display_start(&display) && !eg_ui_render_init(&renderer,&ui,&display));
    eg_ui_render_actions(&renderer,true);
    draw(&renderer);assert(!eg_ui_open(&ui,EG_REF_UPTIME));
    eg_display_region_t action;
    assert(!eg_ui_render_run_control(&renderer,&action));draw(&renderer);
    assert(eg_ui_render_run_control(&renderer,&action) && action.y==106 && action.height==54);
    assert(!eg_addons_set_enabled(&addons,0,false));
    assert(!eg_ui_render_run_control(&renderer,&action));unsigned before=packets;draw(&renderer);assert(packets>before);
    assert(!eg_addons_set_enabled(&addons,0,true));draw(&renderer);assert(eg_ui_render_run_control(&renderer,&action));
    assert(!eg_ui_launch(&ui,NULL,0,3000000,&token));draw(&renderer);
    assert(eg_ui_render_run_control(&renderer,&action));
    assert(!eg_ui_open(&ui,EG_REF_WAIT));draw(&renderer);assert(!eg_ui_render_run_control(&renderer,&action));
    assert(!eg_ui_home(&ui));draw(&renderer);before=packets;draw(&renderer);assert(packets==before);
    assert(!eg_addons_set_enabled(&addons,0,false));draw(&renderer);assert(packets>before);
    assert(!eg_display_stop(&display));
    assert(!eg_ui_shutdown(&ui) && eg_tools_shutdown(&tools));
}
static bool reject_retire;
static esp_err_t retire(void *context,uint8_t owner)
{(void)context;(void)owner;return reject_retire?ESP_FAIL:ESP_OK;}
static void quarantine(void)
{
    eg_addons_t addons={0};eg_tools_t tools={0};eg_tool_prefs_t prefs={0};
    eg_capabilities_t caps;size_t count,groups;
    const eg_tool_descriptor_t *catalog=eg_reference_tools(&count);
    const eg_addon_descriptor_t *group=eg_reference_addons(&groups);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS));
    assert(eg_tools_init(&tools,catalog,count,&caps));
    assert(!eg_addons_init(&addons,&tools,&prefs,group,groups));
    const eg_tool_binding_t binding={.admit=lease,.retire=retire,.context=&addons,.foreground_owner=16,
        .background_owner=EG_RESOURCE_NO_OWNER,.enabled=enabled,.policy_revision=&prefs.disabled_addons};
    assert(!eg_tools_bind(&tools,&binding));reject_retire=true;
    uint32_t token;eg_tool_status_t status;
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=EG_REF_UPTIME},1,&token)==ESP_FAIL && token);
    assert(eg_tools_query(&tools,token,&status) && status.state==EG_TOOL_CLEANUP_FAILED);
    assert(eg_addons_set_enabled(&addons,0,false)==ESP_ERR_INVALID_STATE && !prefs.disabled_addons);
    assert(!eg_addons_set_enabled(&addons,1,false)); /* unrelated bundle stays independently configurable */
    assert(!eg_tools_shutdown(&tools));reject_retire=false;
}
int main(void){persistence();runtime();quarantine();return 0;}
