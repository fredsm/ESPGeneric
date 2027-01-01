/* Owner-task integration. The SDK listener, network, NVS and flash are
 * in memory. The real panel route, HTTPS bridge and managers run together. */
#include "eg_web_panel.h"
#include "esp_https_server.h"
#include "eg_automation_reference.h"
#include "eg_automation_dispatch.h"
#include "eg_automation_store.h"
#include "eg_reference_tools.h"
#include "eg_ota_console.h"
#include "eg_memory.h"
#include "eg_power.h"
#include "esp_sleep.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

eg_network_t *service_network(void);
uint32_t service_download(eg_ota_t *);
void service_disconnect(void);
void service_released(void);
void service_trial(void);
void service_trial_check(bool);

static eg_server_t server;
static eg_https_t https;
static eg_management_auth_t auth;
static eg_management_t management;
static eg_ota_t ota;
static eg_lifecycle_t lifecycle;
static eg_ota_management_t update={&ota,&lifecycle};
static eg_config_state_t core={.value={0,1,0},.status=EG_CONFIG_DEFAULTS};
static eg_tools_t tools;
static eg_automation_t automation;
static eg_automation_store_t store;
static eg_event_bus_t events;
static eg_capabilities_t caps;
static eg_tool_slot_t background;
static unsigned runs;
static uint64_t now;
static bool restart;
static eg_power_t power;
static eg_resources_t resources;
extern unsigned pm_created,pm_held,pm_acquires,pm_releases,pm_fail_acquire;
extern int pm_min,pm_max;
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause(void){return ESP_SLEEP_WAKEUP_UNDEFINED;}
uint64_t esp_sleep_get_ext1_wakeup_status(void){return 0;}
static uint16_t peers(void)
{
    uint16_t blockers=0;
    if(!eg_server_sleep_quiescent(&server))blockers|=EG_POWER_BLOCK_NETWORK;
    if(!eg_ota_sleep_quiescent(&ota)||!eg_management_quiescent(&management))blockers|=EG_POWER_BLOCK_STATE;
    if(!eg_automation_dispatch_sleep_ready(&automation,now))blockers|=EG_POWER_BLOCK_TOOLS;
    return blockers;
}
enum { PANEL=21, UPDATE=23, WORK=2 };
#define panel_held (!!(power.no_sleep_owners&(1u<<PANEL)))
#define ota_held (!!(power.no_sleep_owners&(1u<<UPDATE)))
static esp_err_t hold(unsigned owner,bool on)
{
    return on ? eg_power_request(&power,owner,EG_POWER_REQUIRE_NO_SLEEP) :
                eg_power_release(&power,owner,EG_POWER_REQUIRE_NO_SLEEP);
}
static esp_err_t panel_hold(void *ctx,bool on)
{assert(ctx==&server && panel_held!=on);return hold(PANEL,on);}
static esp_err_t ota_hold(bool on)
{assert(ota_held!=on);return hold(UPDATE,on);}
uint64_t eg_system_uptime_us(void){return now;}
void eg_memory_snapshot(eg_memory_info_t *m){*m=(eg_memory_info_t){0};}
static esp_err_t admit(void *p,uint8_t id){(void)p;assert(id==2);++runs;return ESP_OK;}
static esp_err_t retire(void *p,uint8_t id){(void)p;assert(id==2);return ESP_OK;}
static const eg_tool_binding_t binding={.admit=admit,.retire=retire,.background=&background,
    .foreground_owner=1,.background_owner=2,.events=&events};

void mbedtls_platform_zeroize(void *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
void eg_auth_store_load(eg_auth_store_t *s){*s=(eg_auth_store_t){0};}
bool eg_auth_record_valid(const eg_auth_record_t *r)
{return r && !(r->read_groups&~EG_AUTH_GROUP_MASK) && !(r->write_groups&~r->read_groups);}
eg_config_save_result_t eg_auth_store_save(eg_auth_store_t *s,const eg_config_state_t *c,const eg_auth_record_t *r)
{assert(c==&core && eg_auth_record_valid(r));s->value=*r;s->status=EG_CONFIG_LOADED;return EG_SAVE_OK;}

static httpd_uri_t post,page;
static TickType_t ticks;
static uint8_t request[16],response[EG_MANAGEMENT_API_RESPONSE_MAX];
static size_t received,length;
static char bearer[72];
static FILE *frames;
static unsigned status;
static bool timeout,local=true;
TickType_t xTaskGetTickCount(void){return ticks;}
SemaphoreHandle_t xSemaphoreCreateBinary(void){return &https;}
int xSemaphoreTake(SemaphoreHandle_t h,TickType_t wait)
{
    assert(h==&https && wait);
    if(timeout)ticks+=wait;
    else assert(!eg_server_pump(&server));
    return !timeout;
}
int xSemaphoreGive(SemaphoreHandle_t h){assert(h==&https);return 1;}
void vSemaphoreDelete(SemaphoreHandle_t h){assert(h==&https);}
bool eg_http_local_address(const eg_server_t *s,httpd_req_t *r){assert(s==&server && r);return local;}
httpd_config_t eg_http_config(uint16_t port){assert(port==443);return (httpd_config_t){0};}
esp_err_t eg_http_register_health(eg_server_t *s){assert(s==&server);return ESP_OK;}
esp_err_t httpd_ssl_start(httpd_handle_t *out,const httpd_ssl_config_t *c)
{
    assert(c->transport_mode==HTTPD_SSL_TRANSPORT_SECURE && c->port_secure==443);
    assert(c->servercert && c->prvtkey_pem && !c->session_tickets && c->httpd.max_uri_handlers==3);
    *out=&server;return ESP_OK;
}
esp_err_t httpd_ssl_stop(httpd_handle_t h){assert(h==&server);return ESP_OK;}
esp_err_t httpd_register_uri_handler(httpd_handle_t h,const httpd_uri_t *u)
{
    assert(h==&server);
    if(u->method==HTTP_POST){assert(!strcmp(u->uri,"/api/v1"));post=*u;}
    else {assert(!strcmp(u->uri,"/"));page=*u;}
    return ESP_OK;
}
size_t httpd_req_get_hdr_value_len(httpd_req_t *r,const char *key)
{(void)r;return !strcmp(key,"Authorization")?strlen(bearer):0;}
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *r,const char *key,char *out,size_t n)
{
    (void)r;const char *v=!strcmp(key,"Authorization")?bearer:"application/octet-stream";
    assert(n>strlen(v));strcpy(out,v);return ESP_OK;
}
int httpd_req_recv(httpd_req_t *r,char *out,size_t n)
{
#ifdef EG_LIMIT_HTTPS_MAX
    assert(received+n<=r->content_len && n && n<=6);
#else
    assert(received+n==r->content_len && n);
#endif
    *out=(char)request[received++];return 1; /* deliberately fragmented */
}
esp_err_t httpd_resp_set_hdr(httpd_req_t *r,const char *k,const char *v)
{(void)r;assert(k&&v);return ESP_OK;}
esp_err_t eg_http_reply(httpd_req_t *r,const char *code,const char *type,const void *data,size_t n)
{
    (void)r;assert(sscanf(code,"%u",&status)==1);
    if(!strncmp(type,"text/html",9)){
        assert(n>100 && strstr(data,"Firmware update status"));return ESP_OK;
    }
    assert(n<=sizeof(response));length=n;memcpy(response,data,n);return ESP_OK;
}
static void api(uint8_t op,uint8_t bytes,unsigned expected)
{
    request[0]=1;request[1]=op;request[2]=0;request[3]=bytes;
    httpd_req_t r={.user_ctx=post.user_ctx,.content_len=4u+bytes};
    received=length=status=0;
    assert(post.handler(&r)==(local?ESP_OK:ESP_FAIL) && status==expected);
    assert(https.exchange.phase==EG_HTTPS_EMPTY);
    for(size_t i=0;i<sizeof(https.exchange.token);++i)assert(!https.exchange.token[i]);
    if(status==200)assert(length>=9 && response[0]==1 && response[2]==op && length==9u+response[8]);
    else assert(!length);
}
static void panel_status(unsigned state)
{
    api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,200);
    assert(response[1]==EG_MGMT_OK && length==41 && response[11]==state);
    assert(!memcmp(response+17,(uint8_t[4]){0},4));
    assert(fwrite(response,1,length,frames)==length);
}
static void local_command(const char *s)
{
    char line[64];strcpy(line,s);
    assert(eg_ota_console_line(line,&management,&update,&restart) ||
           eg_automation_console_line(line,&management));
    assert(!management.policy.write_groups && eg_management_quiescent(&management));
}
static esp_err_t save(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    (void)p;assert(!n && lifecycle.mode==EG_BOOT_NORMAL && automation.started);
    out->length=1;out->bytes[0]=eg_automation_store_save(ctx,&automation,&core);return ESP_OK;
}
#ifdef EG_WORK_MONITOR
#include "eg_system_diagnostics.h"
#endif
static const eg_management_operation_t ops[]={
#ifdef EG_WORK_MONITOR
    {.id=EG_MGMT_OP_RESOURCES,.name="resources",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .request_size=1,.response_max=64,.handle=eg_system_resource_diagnostic},
#endif
    {.id=EG_MGMT_OP_OTA_PUBLIC_STATUS,.name="ota-public-status",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .response_max=32,.handle=eg_ota_manage_public_status,.context=&update},
    {.id=EG_MGMT_OP_OTA_STATUS,.name="ota-status",.group=EG_MGMT_OTA,.access=EG_MGMT_READ,
     .response_max=32,.handle=eg_ota_manage_status,.context=&update},
    {.id=EG_MGMT_OP_OTA_COMMAND,.name="ota-command",.group=EG_MGMT_OTA,.access=EG_MGMT_WRITE,
     .request_size=5,.required=EG_CAP_OTA,.handle=eg_ota_manage_command,.context=&update},
    {.id=EG_MGMT_OP_AUTO_REFERENCE,.name="automation-reference",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .request_size=3,.required=EG_CAP_AUTOMATION,.handle=eg_automation_reference_install,.context=&automation},
    {.id=EG_MGMT_OP_AUTO_COMMAND,.name="automation-command",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .request_size=7,.required=EG_CAP_AUTOMATION,.handle=eg_automation_manage_command,.context=&automation},
    {.id=EG_MGMT_OP_AUTO_SAVE,.name="automation-save",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .response_max=1,.required=EG_CAP_AUTOMATION,.handle=save,.context=&store}
};

static void drain(void)
{
    eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    assert(!events.count && !events.dropped);
}

static void soak(const eg_https_identity_t *id)
{
    const uint64_t start=now,minute=UINT64_C(60000000);
    assert(eg_power_shutdown(&power)==ESP_ERR_INVALID_STATE);
    drain();
    pm_fail_acquire=EG_POWER_REQUIRE_PERFORMANCE;
    assert(eg_power_request(&power,WORK,EG_POWER_REQUIRE_PERFORMANCE)==ESP_FAIL);
    assert(!power.performance_owners && pm_held==EG_POWER_REQUIRE_NO_SLEEP);
    for(unsigned i=0;i<24*60;++i){
        now=start+i*minute;
        bool delayed=i%60==0;
        if(delayed){
            assert(!eg_server_stop(&server) && !pm_held && !power.no_sleep_owners);
            service_released();
            assert(!eg_power_set_saving(&power,false));
            eg_power_status_t s;
            assert(!eg_power_status(&power,&s) && s.profile==EG_POWER_NORMAL);
            assert(!eg_power_set_saving(&power,true));
            assert(!eg_web_panel_start(&server,&https,EG_CONN_STA,443,&management,&auth,id));
            drain();
        }
        assert(!eg_power_request(&power,WORK,EG_POWER_REQUIRE_PERFORMANCE));
        assert(!eg_automation_arm(&automation,1,now,now));
        assert(!eg_automation_dispatch_step(&automation,now,0) && automation.tool_token);
        drain();
        if(delayed){
            uint32_t staged=service_download(&ota);
            assert(ota_held && panel_held && pm_held==EG_POWER_REQUIRE_ALL);
            assert(!eg_ota_cancel(&ota,staged) && !ota_held && eg_ota_sleep_quiescent(&ota));
            drain();
        }
        api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,200);
        assert(response[1]==EG_MGMT_OK && eg_management_quiescent(&management));
        eg_power_diag_t d;
        assert(!eg_power_diagnostics(&power,now,&d) && d.status.profile==EG_POWER_PERFORMANCE);
        assert((d.light_blockers&EG_POWER_BLOCK_HOLD) && (d.deep_blockers&EG_POWER_BLOCK_BACKEND));
        now+=delayed?minute-1:100000;
        assert(!eg_automation_dispatch_step(&automation,now,0) && !automation.tool_token);
        eg_automation_status_t st;
        assert(eg_automation_status(&automation,1,&st));
        assert(st.last.outcome==(delayed?EG_AUTO_OUTCOME_TIMEOUT:EG_AUTO_OUTCOME_SUCCESS));
        assert(!eg_power_release(&power,WORK,EG_POWER_REQUIRE_PERFORMANCE));
        drain();
        assert(!eg_power_diagnostics(&power,EG_POWER_NO_DEADLINE,&d));
        assert(d.status.profile==EG_POWER_SAVING && d.status.no_sleep_owners==(1u<<PANEL));
        assert(pm_created==2 && pm_held==EG_POWER_REQUIRE_NO_SLEEP && pm_acquires==pm_releases+1);
        eg_power_idle_result_t idle;
        assert(!eg_power_idle_step(&power,EG_POWER_NO_DEADLINE,&idle) && !idle.timer_us);
    }
    now=start+1440*minute;
    assert(runs==1441 && eg_automation_store_save(&store,&automation,&core)==EG_SAVE_UNCHANGED);
}

int main(int argc,char **argv)
{
    assert(argc==3);bool accept=!strcmp(argv[1],"accept");
    frames=fopen(argv[2],"wb");assert(frames);
    eg_network_t *net=service_network();
    const eg_manager_t manager={.name="core",.id=0,.flags=EG_MANAGER_REQUIRED};
    lifecycle=(eg_lifecycle_t){.mode=EG_BOOT_NORMAL,.valid=true,.attempted=true,.managers=&manager,.count=1};
    lifecycle.states[0]=EG_MANAGER_ACTIVE;
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER|EG_CAP_TOOLS|EG_CAP_AUTOMATION|EG_CAP_OTA|EG_CAP_MANAGEMENT));
    assert(!eg_power_init(&power,&caps,&events) && pm_created==2 && pm_max==CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
#if CONFIG_IDF_TARGET_ESP32S3
    assert(pm_min==80);
#else
    assert(pm_min==40);
#endif
    assert(pm_max>pm_min);
    assert(!eg_power_sleep_bind(&power,&resources,10) && !eg_power_sleep_set_guard(&power,peers));
    assert(!eg_power_set_saving(&power,true));
    size_t count;const eg_tool_descriptor_t *catalog=eg_reference_tools(&count);
    assert(eg_tools_init(&tools,catalog,count,&caps) && !eg_tools_bind(&tools,&binding));
    assert(!eg_automation_init(&automation,&tools,&caps,&events));
    eg_automation_store_load(&store,&automation,&core);
    assert(store.checked && !eg_automation_start(&automation,0));
    assert(!eg_ota_init(&ota,&caps) && !eg_ota_power_bind(&ota,ota_hold) && !ota_held);
    assert(!eg_management_init(&management,ops,sizeof(ops)/sizeof(*ops),&caps,&events));
    eg_management_policy_t policy=management.policy;
    policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_OTA)|EG_MGMT_GROUP(EG_MGMT_AUTOMATION);
    assert(!eg_management_set_policy(&management,policy));
    eg_management_auth_init(&auth);
    assert(!eg_server_init(&server,net,net->connections,20,panel_hold,&server));
    const eg_https_identity_t id={(const uint8_t *)"test certificate",(const uint8_t *)"test key",16,8};
    assert(eg_web_panel_start(&server,&https,EG_CONN_STA,443,&management,&auth,&id)==ESP_ERR_INVALID_STATE);
    uint8_t token[32];memset(token,0x11,sizeof(token));
    assert(eg_management_auth_provision(&auth,&management,&core,token,32,policy.read_groups,0)==EG_SAVE_INVALID);
    assert(eg_management_auth_provision(&auth,&management,&core,token,32,EG_MGMT_GROUP(EG_MGMT_SYSTEM),0)==EG_SAVE_OK);
    assert(!eg_web_panel_start(&server,&https,EG_CONN_STA,443,&management,&auth,&id));
    httpd_req_t get={.user_ctx=page.user_ctx};assert(!page.handler(&get) && status==200);
    api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,401);
    memcpy(bearer,"Bearer ",7);memset(bearer+7,'2',64);
    api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,401);
    memset(bearer+7,'1',64);
    local=false;api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,0);local=true;
#ifdef EG_LIMIT_SESSIONS_MAX
    extern bool test_pressure;
    test_pressure=true;
    api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,503);
    assert(!received);
    extern void test_recover(void);
    test_recover();
    request[4]=2;
    api(EG_MGMT_OP_RESOURCES,1,200);
    assert(length==73 && response[9]==1 && response[13]==2 && response[41]);
    request[4]=0;
#endif
    timeout=true;api(EG_MGMT_OP_OTA_PUBLIC_STATUS,0,503);timeout=false;
    panel_status(EG_OTA_IDLE);
    api(EG_MGMT_OP_OTA_STATUS,0,200);assert(response[1]==EG_MGMT_DENIED);
    api(EG_MGMT_OP_AUTO_COMMAND,7,200);assert(response[1]==EG_MGMT_DENIED && !automation.enabled);
    local_command("auto ref 1 0");local_command("auto enable 1");local_command("auto on");
    local_command("auto save");assert(store.status==EG_CONFIG_LOADED && automation.enabled);
#ifdef EG_LIMIT_AUTOMATION_MAX
    eg_automation_rule_t copy;
    assert(eg_automation_read(&automation,1,&copy));
    copy.id=2;
    test_pressure=true;
    assert(!eg_automation_put(&automation,&copy));
    copy.id=3;
    assert(eg_automation_put(&automation,&copy)==ESP_ERR_NO_MEM);
    test_recover();
    assert(!eg_automation_put(&automation,&copy));
    assert(!eg_automation_remove(&automation,3) && !eg_automation_remove(&automation,2));
#endif
    drain();
    local_command("auto run 1");
    uint32_t token_id=service_download(&ota);
    assert(!eg_ota_sleep_quiescent(&ota) && !restart && ota_held && panel_held);
    panel_status(EG_OTA_STAGED);
    assert(!eg_automation_dispatch_step(&automation,EG_AUTOMATION_BOOT_GRACE_US-1,0) && !runs);
    now=EG_AUTOMATION_BOOT_GRACE_US;
    assert(!eg_automation_dispatch_step(&automation,now,0) && runs==1 && automation.tool_token);
    panel_status(EG_OTA_STAGED);
    now+=100000;
    assert(!eg_automation_dispatch_step(&automation,now,0) && !automation.tool_token);
    assert(!eg_ota_cancel(&ota,token_id));
    soak(&id);
    token_id=service_download(&ota);
    drain();
    request[4]=EG_OTA_CMD_ACTIVATE;memcpy(request+5,&token_id,4);
    api(EG_MGMT_OP_OTA_COMMAND,5,200);assert(response[1]==EG_MGMT_DENIED);
    local_command("ota restart confirm");assert(!restart);
    char activate[48];snprintf(activate,sizeof(activate),"ota activate %u",(unsigned)token_id);
    local_command("ota activate 4294967295");assert(ota.progress.state==EG_OTA_STAGED);
    lifecycle.mode=EG_BOOT_DEGRADED;local_command(activate);panel_status(EG_OTA_STAGED);
    lifecycle.mode=EG_BOOT_NORMAL;local_command(activate);panel_status(EG_OTA_ACTIVATED);
    assert(response[16]==1 && !restart);
    local_command("ota restart confirm");assert(restart);
    service_disconnect();
    assert(eg_server_pump(&server)==ESP_ERR_INVALID_STATE && eg_server_sleep_quiescent(&server));
    service_released();assert(!panel_held && ota_held);
    assert(eg_management_auth_revoke(&auth,&management,&core)==EG_SAVE_OK);
    eg_management_auth_stop(&auth);
    assert(!eg_automation_shutdown(&automation) && !eg_ota_shutdown(&ota) && !ota_held);
    service_trial();
    assert(!eg_ota_init(&ota,&caps) && eg_ota_trial_status(&ota)==EG_OTA_TRIAL_PENDING);
    assert(!eg_ota_power_bind(&ota,ota_hold) && ota_held);
    assert(!eg_automation_init(&automation,&tools,&caps,&events));
    eg_automation_store_load(&store,&automation,&core);
    assert(store.status==EG_CONFIG_LOADED && automation.count==1 && automation.enabled && !automation.started);
    assert(!eg_automation_start(&automation,now) && !eg_automation_dispatch_step(&automation,now,0) && runs==1441);
    restart=false;
    local_command(accept?"ota accept healthy":"ota reject confirm");
    service_trial_check(accept);
    assert(!restart && eg_ota_manage_restart_ready(&update)==!accept && ota_held==!accept);
    assert(!eg_management_shutdown(&management) && !eg_ota_shutdown(&ota) && !ota_held);
    assert(!eg_automation_shutdown(&automation) && eg_tools_shutdown(&tools));
    drain();
    assert(!eg_power_shutdown(&power) && !pm_created && !pm_held && pm_acquires==pm_releases);
    assert(!fclose(frames));
    return 0;
}
