#include "eg_automation_store.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <assert.h>
#include <string.h>

static uint8_t blob[EG_AUTOMATION_STORE_MAX+1],staged[EG_AUTOMATION_STORE_MAX];
static size_t len,staged_len;
static unsigned reads,writes,commits,inits;
static bool initialized,opened,writable,fail_commit,fail_init,fail_deinit,wrong_type;
esp_err_t nvs_flash_init_partition(const char *p)
{assert(!strcmp(p,"eg_config")&&!initialized);++inits;if(fail_init)return ESP_FAIL;initialized=true;return ESP_OK;}
esp_err_t nvs_flash_deinit_partition(const char *p)
{assert(!strcmp(p,"eg_config")&&initialized&&!opened);initialized=false;return fail_deinit?ESP_FAIL:ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,nvs_open_mode_t mode,nvs_handle_t *h)
{assert(initialized&&!opened&&!strcmp(p,"eg_config")&&!strcmp(ns,"automation"));opened=true;writable=mode==NVS_READWRITE;*h=1;return ESP_OK;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *size)
{
    assert(h==1&&opened&&!writable&&!strcmp(key,"rules"));++reads;
    if(wrong_type)return ESP_ERR_NVS_TYPE_MISMATCH;
    if(!len)return ESP_ERR_NVS_NOT_FOUND;
    if(*size<len)return ESP_ERR_NVS_INVALID_LENGTH;
    memcpy(out,blob,len);*size=len;return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *in,size_t size)
{assert(h==1&&opened&&writable&&!strcmp(key,"rules")&&size<=sizeof(staged));++writes;memcpy(staged,in,size);staged_len=size;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h)
{assert(h==1&&opened&&writable);++commits;if(fail_commit)return ESP_FAIL;memcpy(blob,staged,staged_len);len=staged_len;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1&&opened);opened=false;}

#ifndef EG_SERVICES_TEST
static unsigned calls;
static esp_err_t start(void *c,uint8_t o,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{(void)c;(void)o;(void)now;(void)a;(void)n;(void)next;++calls;return ESP_OK;}
static esp_err_t step(void *c,uint8_t o,uint64_t now,eg_tool_next_t *next)
{(void)c;(void)o;(void)now;(void)next;++calls;return ESP_OK;}
static esp_err_t stop(void *c,uint8_t o,eg_tool_exit_t r)
{(void)c;(void)o;(void)r;++calls;return ESP_OK;}
static esp_err_t lease(void *c,uint8_t o){(void)c;(void)o;++calls;return ESP_OK;}
static const eg_tool_ops_t simple={.start=start,.step=step,.stop=stop};
static const eg_tool_ops_t typed={.start=start,.step=step,.stop=stop,.argument_types={EG_TOOL_VALUE_BOOL,EG_TOOL_VALUE_TEXT}};
static const eg_tool_descriptor_t catalog[]={
    {.id=1,.name="plain",.ops=&simple,.flags=EG_TOOL_BACKGROUND},
    {.id=2,.name="typed",.ops=&typed,.flags=EG_TOOL_BACKGROUND}};
static eg_automation_rule_t rule(uint16_t id)
{return (eg_automation_rule_t){.id=id,.tool_id=1,.name="test",.enabled=1};}
static void reset(eg_automation_t *m,eg_tools_t *t,eg_capabilities_t *c,eg_event_bus_t *b)
{assert(eg_automation_shutdown(m)==ESP_OK);assert(eg_automation_init(m,t,c,b)==ESP_OK);}
static void observer(const eg_event_t *e,void *c){(void)e;(void)c;}
static void checksum(void)
{
    uint32_t v=UINT32_MAX;
    for(size_t i=0;i<len;++i){if(i>=8&&i<12)continue;v^=blob[i];for(unsigned j=0;j<8;++j)v=(v>>1)^((v&1)?UINT32_C(0xedb88320):0);}
    v=~v;for(unsigned i=0;i<4;++i)blob[8+i]=(uint8_t)(v>>(8*i));
}
int main(void)
{
    eg_automation_t m={0};eg_tools_t t={0};eg_capabilities_t c={0};
    eg_event_bus_t b={0};eg_tool_slot_t bg={0};eg_automation_store_t state={0};
    eg_tool_binding_t binding={.admit=lease,.retire=lease,.events=&b,.background=&bg,.foreground_owner=1,.background_owner=2};
    eg_config_state_t core={.value={0,1,0},.status=EG_CONFIG_DEFAULTS};
    assert(eg_capabilities_init(&c,0,0,EG_CAP_AUTOMATION|EG_CAP_TOOLS));
    assert(eg_tools_init(&t,catalog,2,&c)&&eg_tools_bind(&t,&binding)==ESP_OK);
    assert(eg_automation_init(&m,&t,&c,&b)==ESP_OK);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_BLOCKED&&inits==0);
    eg_automation_store_load(&state,&m,&core);
    assert(state.status==EG_CONFIG_DEFAULTS&&state.checked&&inits==1&&!m.enabled&&!m.started);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_UNCHANGED&&!writes);
    eg_automation_rule_t r=rule(9),out;
    r.trigger=EG_AUTOMATION_EVENT;r.event_type=EG_EVENT_STORAGE_VOLUME;r.event_source=EG_AUTOMATION_EVENT_ANY;
    r.event_detail=3;r.event_op=EG_AUTO_EVENT_LT;r.event_value=INT32_MIN;r.interval_s=5;r.initial_delay_s=1;
    r.required_ready=EG_CAP_STORAGE;r.timeout_s=12;r.tool_id=2;r.argument_count=2;
    r.arguments[0]=(eg_automation_argument_t){.type=EG_TOOL_VALUE_BOOL,.value=1};
    r.arguments[1]=(eg_automation_argument_t){.type=EG_TOOL_VALUE_TEXT,.value=3};
    memset(r.text,'x',sizeof(r.text));memcpy(r.text+3,"sample",7);memset(r.name,'z',sizeof(r.name));memcpy(r.name,"Event",6);
    assert(eg_automation_put(&m,&r)==ESP_OK);
    r=rule(1);r.trigger=EG_AUTOMATION_BOOT;r.initial_delay_s=3;assert(eg_automation_put(&m,&r)==ESP_OK);
    r=rule(2);r.trigger=EG_AUTOMATION_CALENDAR;r.utc_minute=1439;r.weekdays=127;r.enabled=0;
    assert(eg_automation_put(&m,&r)==ESP_OK);
    r=rule(3);r.trigger=EG_AUTOMATION_INTERVAL;r.interval_s=5;assert(eg_automation_put(&m,&r)==ESP_OK);
    for(uint16_t id=4;id<=7;++id){r=rule(id);assert(eg_automation_put(&m,&r)==ESP_OK);}
    assert(eg_automation_count(&m)==8&&eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_OK&&writes==1&&commits==1);
    assert(len==EG_AUTOMATION_STORE_MAX&&blob[3]==1&&blob[4]==1&&blob[5]==8&&blob[12]==1);
    const size_t event=EG_AUTOMATION_STORE_HEADER+7*EG_AUTOMATION_STORE_RULE;
    assert(blob[event]==9&&blob[event+66]==0&&blob[event+69]=='s'&&blob[event+76]==0&&blob[event+48]==0);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_UNCHANGED&&writes==1);
    uint8_t good[EG_AUTOMATION_STORE_MAX];memcpy(good,blob,len);
    reset(&m,&t,&c,&b);
    eg_automation_store_load(&state,&m,&core);
    assert(state.status==EG_CONFIG_LOADED&&m.count==8&&m.enabled&&!m.started&&m.event_count==1);
    assert(eg_automation_next_due(&m)==UINT64_MAX&&calls==0);
    assert(eg_automation_read(&m,9,&out)&&out.event_value==INT32_MIN&&out.arguments[1].value==3);
    assert(!strcmp(out.text+3,"sample")&&out.timeout_s==12&&out.required_ready==EG_CAP_STORAGE);
    assert(eg_automation_read(&m,2,&out)&&!out.enabled&&out.utc_minute==1439);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_UNCHANGED&&writes==1);
    assert(eg_automation_start(&m,100)==ESP_OK&&eg_automation_next_due(&m)==2000100&&!calls);
    assert(eg_automation_pump(&m,5000100)==ESP_OK);
    uint32_t token;assert(eg_automation_claim(&m,&out,&token)==ESP_OK);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_BLOCKED);
    assert(eg_automation_finish(&m,token,ESP_OK)==ESP_OK);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_UNCHANGED&&writes==1);
    reset(&m,&t,&c,&b);
    unsigned before=inits;core.value.safe_boot=1;
    eg_automation_store_load(&state,&m,&core);
    assert(state.status==EG_CONFIG_UNAVAILABLE&&inits==before&&!m.enabled&&!m.count);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_BLOCKED&&inits==before);
    core.value.safe_boot=0;
    blob[3]=2;eg_automation_store_load(&state,&m,&core);
    assert(state.status==EG_CONFIG_UNSUPPORTED&&!m.count&&!m.enabled&&writes==1);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_BLOCKED&&blob[3]==2);
    memcpy(blob,good,len);blob[20]^=1;
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_INVALID&&!m.count&&!m.enabled);
    memcpy(blob,good,len);blob[event]=7;checksum(); /* duplicate ID, after seven restored */
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_INVALID&&!m.count&&!m.event_count&&!m.enabled);
    memcpy(blob,good,len);blob[event+2]=99;checksum(); /* absent tool */
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_INVALID&&!m.count&&!m.enabled);
    memcpy(blob,good,len);blob[event+66]='x';checksum(); /* noncanonical unused text */
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_INVALID&&!m.count&&!m.event_count);
    memcpy(blob,good,len);wrong_type=true;eg_automation_store_load(&state,&m,&core);
    assert(state.status==EG_CONFIG_INVALID&&!m.count);wrong_type=false;
    ++len;eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_INVALID&&!m.count);--len;
    fail_deinit=true;eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_UNAVAILABLE&&!m.count);fail_deinit=false;
    fail_init=true;eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_UNAVAILABLE&&!m.count);fail_init=false;
    assert(!initialized&&!opened&&writes==1);
    for(unsigned i=0;i<EG_EVENT_SUBSCRIBERS;++i)assert(eg_events_subscribe(&b,(uint16_t)(i+1),observer,NULL));
    eg_automation_store_load(&state,&m,&core);
    assert(state.status==EG_CONFIG_UNAVAILABLE&&!m.count&&!m.event_count&&!m.enabled);
    for(unsigned i=0;i<EG_EVENT_SUBSCRIBERS;++i)assert(eg_events_unsubscribe(&b,(uint16_t)(i+1),observer,NULL));
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_LOADED&&m.enabled);
    blob[4]=0;checksum(); /* valid externally changed record, never overwrite */
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_BLOCKED&&writes==1&&blob[4]==0);
    reset(&m,&t,&c,&b);memcpy(blob,good,len);
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_LOADED);
    assert(eg_automation_set_rule_enabled(&m,1,false)==ESP_OK);
    fail_commit=true;
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_IO&&state.status==EG_CONFIG_UNAVAILABLE);
    assert(!initialized&&!opened&&writes==2&&commits==2&&!memcmp(blob,good,len));
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_BLOCKED);fail_commit=false;
    reset(&m,&t,&c,&b);
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_LOADED);
    assert(eg_automation_set_enabled(&m,false)==ESP_OK);
    while(eg_automation_count(&m)){assert(eg_automation_at(&m,0,&out)&&eg_automation_remove(&m,out.id)==ESP_OK);}
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_OK&&len==EG_AUTOMATION_STORE_HEADER);
    reset(&m,&t,&c,&b);
    eg_automation_store_load(&state,&m,&core);assert(state.status==EG_CONFIG_LOADED&&!m.count&&!m.enabled);
    assert(eg_automation_store_save(&state,&m,&core)==EG_SAVE_UNCHANGED&&writes==3);
    assert(eg_automation_shutdown(&m)==ESP_OK&&eg_tools_shutdown(&t)&&calls==0&&reads>0);
    return 0;
}
#endif
