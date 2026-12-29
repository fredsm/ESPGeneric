#include "eg_panel_console.h"
#include <assert.h>
#include <string.h>
static eg_server_t s;
static eg_management_t m;
static eg_management_auth_t a;
static eg_config_state_t config;
static eg_network_t network;
static unsigned starts,stops,provisions,revokes;
static bool fail_start,fail_stop,lose_link,fail_pump,quarantine_start;
static const eg_management_operation_t tool_op={.name="tool-run",.group=EG_MGMT_TOOLS,.access=EG_MGMT_WRITE};
static bool scope;
size_t eg_management_count(const eg_management_t *mg){assert(mg==&m);return scope?1:0;}
const eg_management_operation_t *eg_management_at(const eg_management_t *mg,size_t i)
{assert(mg==&m);return scope&&!i?&tool_op:NULL;}
eg_management_code_t eg_management_set_policy(eg_management_t *mg,eg_management_policy_t p)
{assert(mg==&m);m.policy=p;return EG_MGMT_OK;}
bool eg_server_sleep_quiescent(const eg_server_t *x)
{return x->initialized&&!x->active&&!x->quarantined;}
esp_err_t eg_net_pump(eg_network_t *x,TickType_t ticks){assert(x==&network&&!ticks);return fail_pump?ESP_FAIL:ESP_OK;}
esp_err_t eg_web_panel_start(eg_server_t *x,eg_https_t *h,unsigned kind,uint16_t port,
    eg_management_t *mg,eg_management_auth_t *au,const eg_https_identity_t *id)
{
    assert(x==&s&&h&&kind==EG_CONN_STA&&port==443&&mg==&m&&au==&a);
    assert(id->certificate_len==2&&id->key_len==2&&id->certificate[0]==1&&id->certificate[1]==2&&
           id->key[0]==3&&id->key[1]==4);
    ++starts;if(fail_start){x->quarantined=quarantine_start;return ESP_FAIL;}
    x->active=true;return ESP_OK;
}
esp_err_t eg_server_stop(eg_server_t *x)
{
    assert(x==&s&&x->active);++stops;x->active=false;
    if(fail_stop){x->quarantined=true;return ESP_FAIL;}
    return ESP_OK;
}
esp_err_t eg_server_pump(eg_server_t *x)
{if(lose_link)return eg_server_stop(x);return ESP_OK;}
eg_config_save_result_t eg_management_auth_provision(eg_management_auth_t *au,eg_management_t *mg,
    const eg_config_state_t *c,const uint8_t *token,size_t n,uint16_t read,uint16_t write)
{
    assert(au==&a&&mg==&m&&c==&config&&n==32&&read==m.policy.read_groups);
    assert(!write||(scope&&write==EG_MGMT_GROUP(EG_MGMT_TOOLS)));
    for(size_t i=0;i<n;++i)assert(token[i]==(i<16?0x11:0x22));
    a.store.status=EG_CONFIG_LOADED;a.store.value.read_groups=read;a.store.value.write_groups=write;
    ++provisions;return EG_SAVE_OK;
}
eg_config_save_result_t eg_management_auth_revoke(eg_management_auth_t *au,eg_management_t *mg,
    const eg_config_state_t *c)
{assert(au==&a&&mg==&m&&c==&config);++revokes;a.store.value.write_groups=0;return EG_SAVE_OK;}
static void line(eg_panel_console_t *p,const char *text)
{
    char b[64];memset(b,0,sizeof(b));strcpy(b,text);
    assert(eg_panel_console_line(b,p));
    for(size_t i=0;i<strlen(text);++i)assert(!b[i]);
}
static void stage(eg_panel_console_t *p)
{
    line(p,"panel begin 2 2");assert(p->https);
    line(p,"panel cert 0102");line(p,"panel key 0304");assert(p->cert_used==2&&p->key_used==2);
}
int main(void)
{
    eg_panel_console_t p={.server=&s,.management=&m,.auth=&a,.config=&config};
    s.initialized=true;s.network=&network;m.initialized=true;m.policy.enabled=true;m.policy.read_groups=3;a.initialized=true;
    char unrelated[]="tool list";assert(!eg_panel_console_line(unrelated,&p)&&!strcmp(unrelated,"tool list"));
    assert(eg_panel_console_wait(&p)==UINT32_MAX);
    line(&p,"panel begin 4097 1");assert(!p.https);
    line(&p,"panel begin 2 2");
    line(&p,"panel cert 010203");assert(!p.cert_used);
    line(&p,"panel cert 01xx");assert(!p.cert_used);
    line(&p,"panel cert 0102");
    line(&p,"panel start sta");assert(!starts);
    line(&p,"panel key 0304");assert(p.key_used==2);
    line(&p,"panel token2 22222222222222222222222222222222");assert(!p.token_parts);
    line(&p,"panel token1 11111111111111111111111111111111");assert(p.token_parts==1);
    line(&p,"panel provision");assert(!p.token_parts&&!provisions);
    line(&p,"panel token1 11111111111111111111111111111111");
    line(&p,"panel token2 22222222222222222222222222222222");
    line(&p,"panel provision");assert(provisions==1&&!p.token_parts);
    for(unsigned i=0;i<32;++i)assert(!p.token[i]);
    line(&p,"panel start sta");assert(starts==1&&p.started&&s.active);
    line(&p,"panel begin 1 1");assert(p.cert_len==2);
    line(&p,"panel revoke");assert(!revokes);
    assert(eg_panel_console_wait(&p)==10);
    line(&p,"panel stop");assert(stops==1&&!p.https&&!p.started);
    line(&p,"panel revoke");assert(revokes==1);
    line(&p,"panel tools on");assert(!m.policy.write_groups);
    scope=true;m.policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_TOOLS)|EG_MGMT_GROUP(EG_MGMT_STORAGE);
    line(&p,"panel token1 11111111111111111111111111111111");
    line(&p,"panel token2 22222222222222222222222222222222");
    line(&p,"panel provision tools");assert(provisions==2&&m.policy.write_groups==EG_MGMT_GROUP(EG_MGMT_TOOLS)&&p.tool_granted);
    line(&p,"panel tools off");assert(!m.policy.write_groups&&!p.tool_granted);
    line(&p,"panel tools on");assert(m.policy.write_groups&&p.tool_granted);
    stage(&p);line(&p,"panel start sta");lose_link=true;assert(eg_panel_console_wait(&p)==UINT32_MAX&&!p.https&&!m.policy.write_groups);lose_link=false;
    stage(&p);line(&p,"panel tools on");assert(p.tool_granted);
    fail_pump=true;line(&p,"panel start sta");assert(p.https&&!p.started&&!p.tool_granted&&!m.policy.write_groups);fail_pump=false;
    line(&p,"panel tools on");fail_start=true;line(&p,"panel start sta");assert(!p.https&&!p.started&&!p.tool_granted&&!m.policy.write_groups);fail_start=false;
    stage(&p);line(&p,"panel tools on");fail_start=quarantine_start=true;line(&p,"panel start sta");
    assert(p.https&&p.started&&s.quarantined&&!p.tool_granted&&!m.policy.write_groups);
    fail_start=quarantine_start=s.quarantined=false;assert(eg_panel_console_close(&p)==ESP_OK&&!p.https);
    m.policy.enabled=false;line(&p,"panel tools on");assert(!p.tool_granted&&!m.policy.write_groups);m.policy.enabled=true;
    stage(&p);line(&p,"panel start sta");lose_link=true;assert(eg_panel_console_wait(&p)==UINT32_MAX&&!p.https);lose_link=false;
    m.policy.write_groups=EG_MGMT_GROUP(EG_MGMT_TOOLS);line(&p,"panel tools on");assert(!p.tool_granted);
    stage(&p);line(&p,"panel start sta");line(&p,"panel stop");assert(m.policy.write_groups==EG_MGMT_GROUP(EG_MGMT_TOOLS));
    line(&p,"panel tools off");assert(!m.policy.write_groups);
    stage(&p);line(&p,"panel tools on");line(&p,"panel start sta");fail_stop=true;assert(eg_panel_console_close(&p)==ESP_FAIL&&p.https&&p.started&&!m.policy.write_groups&&!p.tool_granted);
    assert(eg_panel_console_close(&p)==ESP_ERR_INVALID_STATE&&p.https);
    /* Mock confirmed native quiescence to free retained test allocation. */
    s.quarantined=false;assert(eg_panel_console_close(&p)==ESP_OK&&!p.https);
    return 0;
}
