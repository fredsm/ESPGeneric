/* Panel Studio native owner. Called only by the single UI/management task.
 * v1 operations 30..33 carry exactly 64 bytes: action, browser nonce[16],
 * monotonic mutation number LE32, then 43 action-specific bytes. */
#include "eg_panel_access.h"
#ifdef EG_LOCK
#include "eg_lock.h"
#endif
#if defined(EG_BUILD_HAS_OTA_LOCAL) && defined(EG_BUILD_HAS_OTA_MANAGEMENT) && defined(EG_INSPECTOR)
#define ST_SIGNED_LOCAL
#endif
#include <string.h>
#include <stdio.h>

enum { ST_STATUS,ST_JOIN,ST_END,ST_VIEW,ST_DRIVE,ST_HIDE,ST_CELL,ST_SWIPE,
       ST_LIGHT,ST_LAYOUT,ST_TOOL,ST_ADDON,ST_FILES,ST_HINT,ST_CLEAR,ST_EXTEND,
       ST_LIST=20,ST_READ,ST_BEGIN,ST_WRITE,ST_FINISH,ST_CANCEL,ST_DELETE,ST_RENAME,
       ST_RESTORE=30,ST_RULE,ST_UPDATE };
static struct {
    uint8_t client[16],pending,approval,data[43],result;
    uint32_t last,revision,expires,view,drive,files,ip,generation,frame;
    bool live,editing;
    char prompt[26];
} desk;
static uint32_t studio_ms(void){return (uint32_t)(eg_system_uptime_us()/1000);}
static uint32_t studio_get(const uint8_t *p)
{return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void studio_put(uint8_t *p,uint32_t v)
{for(unsigned j=0;j<4;j++)p[j]=(uint8_t)(v>>(8*j));}
static bool studio_due(uint32_t until){return (int32_t)(studio_ms()-until)>=0;}
static unsigned studio_clock(unsigned op){return eg_panel_access(op,studio_ms(),0,NULL);}
static bool studio_private(void)
{
    if(!shell.services || shell.locked || shell.sleeping || shell.router->modal ||
       shell.route==SH_MANAGE || shell.route==SH_RECENT || shell.route==SH_DETAIL)return true;
#ifdef EG_LOCK
    if(eg_lock.locked || eg_shell_private(&shell))return true;
#endif
    return false;
}
static uint32_t studio_version(void)
{
    uint32_t v=desk.frame+1;
    const unsigned char *p=(const unsigned char *)shell.cells;
    for(size_t j=0;j<shell.count*sizeof(*shell.cells);j++)v=(v^p[j])*16777619u;
    return v;
}
#ifdef EG_INSPECTOR
#include "studio_files.inc"
#else
static void studio_cleanup(void){}
#endif
static void studio_label(const char *text)
{
    snprintf(desk.prompt,sizeof(desk.prompt),"%s",text);
    shell_services.panel_prompt=desk.prompt;
    shell_services.value[SH_PANEL]=desk.live || desk.pending;
    if(shell.services)eg_shell_refresh(&shell);
}
#ifdef EG_GPS
gps_point_t eg_panel_hint;
static uint32_t hint_deadline;
static void hint_clear(void){eg_panel_hint=(gps_point_t){0};hint_deadline=0;}
#endif
static void studio_end(void)
{
#ifdef EG_GPS
    hint_clear();
#endif
    studio_cleanup();
    studio_clock(P_END);
    memset(&desk,0,sizeof desk);
    eg_management_policy_t policy=management.policy;
    policy.write_groups&=~(EG_MGMT_GROUP(EG_MGMT_PERIPHERALS)|EG_MGMT_GROUP(EG_MGMT_STORAGE));
    if(management.initialized)(void)eg_management_set_policy(&management,policy);
    studio_label("Panel");
}
static void studio_takeover(void)
{
    if(!desk.live)return;
    desk.frame++;
    if(studio_clock(P_STATE)&8){
        studio_clock(P_TAKEOVER);
        if(!desk.pending)studio_label("Viewing");
    }
}
static void studio_guard(void)
{
#ifdef EG_GPS
    if(hint_deadline && studio_due(hint_deadline))hint_clear();
#endif
    if(!desk.pending && !desk.live)return;
    if(!management_server.active || management_server.ip!=desk.ip ||
       management_server.generation!=desk.generation || shell.sleeping || shell.locked
#ifdef EG_LOCK
       || eg_lock.locked
#endif
       ){studio_end();return;}
    if(desk.live && !studio_clock(P_REMAIN)){studio_end();return;}
    unsigned state=studio_clock(P_STATE);
    if(studio_private() || shell_services.pressure || state==16){
        if(!desk.live){studio_end();return;}
        studio_clock(P_HIDE);studio_cleanup();desk.files=0;desk.pending=0;
        const char *label=state==16?"Resume":"Panel stop";
        if(strcmp(desk.prompt,label))studio_label(label);
        return;
    }
    if(desk.pending && studio_due(desk.expires)){
        if(!desk.live){studio_end();return;}
        desk.pending=0;desk.result=2;studio_label("Panel stop");
    }
    if((state&4) && studio_due(desk.view)){
        studio_clock(P_HIDE);
        if(!desk.pending)studio_label("Panel stop");
    }else if((state&8) && studio_due(desk.drive))studio_takeover();
    if(desk.files && studio_due(desk.files)){studio_cleanup();desk.files=0;}
}
static esp_err_t studio_change(unsigned op,const uint8_t *data)
{
    eg_managers_t *m=&ui_managers;
    if(m->editing || m->pressure || m->revision!=studio_get(data))return ESP_ERR_INVALID_STATE;
    if(op==ST_ADDON)return eg_managers_inspect(m);
    unsigned scope=op==ST_TOOL?MG_POLICY:op==ST_LIGHT?MG_DISPLAY:MG_LAYOUT;
    eg_managers_begin(m,scope);
    bool valid=false;
    if(scope==MG_DISPLAY && data[4]>=5 && data[4]<=100){
        m->draft.display.brightness=data[4];valid=true;
    }else if(scope==MG_POLICY && data[4] && data[4]<=3){
        valid=eg_managers_toggle(m,data[4]);
    }else if(scope==MG_LAYOUT){
        mg_layout_t *l=&m->draft.layout;
        memcpy(l->screens,data+4,3);l->count=3;l->cols=data[7];l->rows=data[8];l->list=data[9];
        memcpy(l->controls,data+10,MG_CONTROLS);
        valid=eg_manager_valid_layout(l);
    }
    esp_err_t e=valid?eg_managers_commit(m,studio_get(data),true):ESP_ERR_INVALID_ARG;
    if(e)eg_managers_cancel(m);
    else eg_shell_refresh(&shell);
    return e;
}
static esp_err_t studio_ask(unsigned op,const uint8_t *data,const char *label)
{
    if(desk.pending)return ESP_ERR_INVALID_STATE;
    if(op==ST_DELETE || op==ST_HINT)studio_clock(P_HIDE);
    desk.pending=op;desk.expires=studio_ms()+30000;
    desk.revision=ui_managers.revision;
    memcpy(desk.data,data,sizeof desk.data);
    desk.result=0;studio_label(label);
    return ESP_OK;
}
#ifndef EG_STUDIO_HOST
#include "mbedtls/md.h"
#endif
static bool studio_tag(const uint8_t *value,uint8_t *tag)
{
    uint8_t message[32]="layout-v1";
    memcpy(message+10,value,22);
    uint8_t digest[32];
    const uint8_t *key=management_auth.store.value.digest;
#ifdef EG_STUDIO_HOST
    unsigned count=0;
    if(!HMAC(EVP_sha256(),key,32,message,sizeof message,digest,&count) || count!=32)return false;
#else
    const mbedtls_md_info_t *info=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if(!info || mbedtls_md_hmac(info,key,32,message,sizeof message,digest))return false;
#endif
    memcpy(tag,digest,16);memset(digest,0,sizeof digest);return true;
}
static bool studio_valid_tag(const uint8_t *d)
{
    uint8_t tag[16],diff=0;
    if(!studio_tag(d+4,tag))return false;
    for(unsigned j=0;j<16;j++)diff|=tag[j]^d[j+26];
    return !diff;
}
static esp_err_t studio_local(void)
{
    studio_guard();
    if(studio_private() || shell_services.pressure || !management_server.active)return ESP_ERR_INVALID_STATE;
    if(!desk.pending){
        if(studio_clock(P_STATE)==16){
            if(!studio_clock(P_RESUME))return ESP_ERR_INVALID_STATE;
            studio_label("Panel stop");return ESP_OK;
        }
        if(desk.live){studio_end();return ESP_OK;}
        /* A local tap arms one short pairing window. Never grants a browser by itself. */
        eg_management_policy_t p=management.policy;
        p.write_groups|=management_auth.store.value.write_groups&p.read_groups&
            (EG_MGMT_GROUP(EG_MGMT_PERIPHERALS)|EG_MGMT_GROUP(EG_MGMT_STORAGE));
        if(eg_management_set_policy(&management,p))return ESP_ERR_INVALID_STATE;
        desk.ip=management_server.ip;desk.generation=management_server.generation;
        desk.pending=255;desk.expires=studio_ms()+60000;studio_label("Pair now");
        return ESP_OK;
    }
    if(desk.pending==255){studio_end();return ESP_OK;}
    unsigned op=desk.pending;
    desk.pending=0;
    esp_err_t e=ESP_OK;
    if(op==ST_JOIN){
        char ticket[65];
        for(unsigned j=0;j<32;j++)snprintf(ticket+2*j,3,"%02x",desk.client[j%16]);
        desk.live=eg_panel_access(P_ISSUE,studio_ms(),desk.editing,ticket) &&
                  eg_panel_access(P_PAIR,studio_ms(),0,ticket);
        memset(ticket,0,sizeof ticket);
        if(!desk.live){studio_end();return ESP_FAIL;}
    }else if(!studio_clock(P_READ) || ui_managers.revision!=desk.revision)e=ESP_ERR_INVALID_STATE;
    else if(op==ST_VIEW){studio_clock(P_VIEW);desk.view=studio_ms()+120000;}
    else if(op==ST_DRIVE && studio_clock(P_CONTROL))desk.drive=studio_ms()+60000;
    else if(op==ST_EXTEND)studio_clock(P_EXTEND);
    else if(op==ST_FILES && desk.editing)desk.files=studio_ms()+120000;
    else if(op==ST_RESTORE && desk.editing && studio_valid_tag(desk.data))e=studio_change(op,desk.data);
#ifdef EG_GPS
    else if(op==ST_HINT && desk.editing && eg_gps_manual_point((const char *)desk.data,&eg_panel_hint))
        hint_deadline=studio_ms()+120000;
#endif
#ifdef EG_INSPECTOR
    else if(op==ST_DELETE && desk.editing && desk.files)e=studio_remove(desk.data);
#ifdef ST_SIGNED_LOCAL
    else if(op==ST_UPDATE && desk.editing && desk.files && !transfer19.handle &&
            lifecycle.mode==EG_BOOT_NORMAL && eg_management_quiescent(&management) &&
            management.policy.enabled && (management.policy.read_groups&EG_MGMT_GROUP(EG_MGMT_OTA))){
        eg_storage_volume_info_t v;
        e=ESP_ERR_INVALID_STATE;
        if(studio_volume(desk.data[0],&v) &&
           studio_get(desk.data+1)==inspector.watch.generation[desk.data[0]] &&
           studio_get(desk.data+5)==inspector.watch.revision){
            eg_ota_stream_result_t result;
            uint8_t scratch[EG_OTA_STREAM_BUFFER_BYTES];
            e=eg_ota_local_install(&ota,&storage,M_OTA,v.id,"firmware.manifest","firmware.bin",
                                   scratch,sizeof scratch,&result);
        }
    }
#endif
#endif
    else e=ESP_ERR_NOT_SUPPORTED;
    desk.result=e?2:1;
    studio_label(studio_clock(P_STATE)&8?"Control":studio_clock(P_STATE)&4?"Viewing":"Panel stop");
    return e;
}

static uint32_t studio_board(void)
{
    uint32_t code=2166136261u;
#ifdef EG_STUDIO_HOST
    const char *name="offline-test";
#else
    const char *name=eg_board_info()->id;
#endif
    while(*name)code=(code^(uint8_t)*name++)*16777619u;
    return code;
}

static esp_err_t studio_request(void *ctx,const uint8_t *in,size_t n,eg_management_value_t *out)
{
    if(!ctx || !in || n!=64 || !out)return ESP_ERR_INVALID_ARG;
    unsigned role=*(unsigned *)ctx,op=in[0];
    const uint8_t *d=in+21;
    uint32_t sequence=studio_get(in+17);
    uint8_t *b=out->bytes;
    studio_guard();
    if(!shell.services || !management_server.active)return ESP_ERR_INVALID_STATE;
    if(op==ST_JOIN){
        if(role>1 || desk.pending!=255 || !sequence || studio_private() || shell_services.pressure)
            return ESP_ERR_INVALID_STATE;
        desk.pending=0;
        memcpy(desk.client,in+1,16);
        desk.editing=role==1;desk.last=sequence;
        char label[26];
        snprintf(label,sizeof label,"%02X%02X %s?",in[1],in[2],role?"Edit":"View");
        return studio_ask(op,d,label);
    }
    if(memcmp(in+1,desk.client,16) || (!desk.live && desk.pending!=ST_JOIN))return ESP_ERR_INVALID_STATE;
    unsigned state=studio_clock(P_STATE);
    if(op==ST_STATUS && !role){
        memset(b,0,64);out->length=64;
        b[0]=state;b[1]=desk.pending;b[2]=desk.result;b[3]=studio_private() || shell_services.pressure || state==16;
        studio_put(b+4,studio_clock(P_REMAIN)/1000);
        if(!desk.live || b[3])return ESP_OK;
        studio_put(b+8,ui_managers.revision);studio_put(b+12,studio_version());
        b[16]=shell.w;b[17]=shell.w>>8;b[18]=shell.h;b[19]=shell.h>>8;
        b[20]=shell.count;b[21]=shell.route;b[22]=ui_managers.live.display.brightness;
        const mg_layout_t *l=&ui_managers.live.layout;
        memcpy(b+24,l->screens,3);b[27]=l->cols;b[28]=l->rows;b[29]=l->list;
        memcpy(b+30,l->controls,12);
        for(unsigned i=0;i<3;i++)b[42+i]=eg_managers_disabled(&ui_managers.live.policy,i+1);
#ifdef EG_INSPECTOR
        b[45]=desk.files?2:1;
#ifdef ST_SIGNED_LOCAL
        b[23]=1;
#endif
#endif
#ifdef EG_GPS
        b[46]=1+!!eg_gps.fresh;studio_put(b+47,eg_gps.saved);studio_put(b+51,eg_gps.gaps);
        b[55]=eg_gps.pack_count;b[63]=hint_deadline!=0;
#endif
        b[56]=ui_managers.live.package.active.version;
        b[57]=ui_managers.io.candidate && ui_managers.io.verify;
        b[58]=shell_services.battery<0?255:shell_services.battery;
        studio_put(b+59,studio_board());
        return ESP_OK;
    }
    if(!sequence || sequence<=desk.last)return ESP_ERR_INVALID_STATE;
    desk.last=sequence;
    if(op==ST_END){studio_end();return ESP_OK;}
    if(!desk.live || !studio_clock(P_READ) || studio_private() || shell_services.pressure)
        return ESP_ERR_INVALID_STATE;
    if(op==ST_CELL && !role){
        if(!(state&4) || d[4]>=shell.count || studio_get(d)!=studio_version())return ESP_ERR_INVALID_STATE;
        const eg_shell_cell_t *c=&shell.cells[d[4]];
        const uint16_t v[]={c->box.x,c->box.y,c->box.width,c->box.height};
        for(unsigned i=0;i<4;i++){b[2*i]=v[i];b[2*i+1]=v[i]>>8;}
        b[8]=c->style;b[9]=c->scale;
        size_t len=strnlen(c->text,sizeof c->text);
        memcpy(b+10,c->text,len);out->length=10+len;
        return ESP_OK;
    }
    if(!studio_clock(P_ACTIVITY))return ESP_ERR_INVALID_STATE;
    if(op==ST_HIDE && !role){studio_clock(P_HIDE);desk.pending=0;studio_label("Panel stop");return ESP_OK;}
    if(desk.pending)return ESP_ERR_INVALID_STATE;
    if(!role){
        if(op==ST_VIEW)return studio_ask(op,d,"Share 2m?");
        if(op==ST_EXTEND)return studio_ask(op,d,"Add 30m?");
        return ESP_ERR_NOT_SUPPORTED;
    }
    if(!desk.editing || !studio_clock(P_MANAGER))return ESP_ERR_INVALID_STATE;
#ifdef EG_INSPECTOR
    if(role>=2){
        if(!desk.files || (role==2 && op!=ST_LIST && op!=ST_READ))return ESP_ERR_INVALID_STATE;
#ifdef ST_SIGNED_LOCAL
        if(role==3 && op==ST_UPDATE && !transfer19.handle){
            eg_storage_volume_info_t v;
            if(!studio_volume(d[0],&v))return ESP_ERR_INVALID_STATE;
            uint8_t payload[43]={d[0]};
            studio_put(payload+1,inspector.watch.generation[d[0]]);
            studio_put(payload+5,inspector.watch.revision);
            return studio_ask(op,payload,d[0]?"Stage V2?":"Stage V1?");
        }
#endif
        return studio_files(op,d,out);
    }
    if(op==ST_FILES)return studio_ask(op,d,"Files 2m?");
#endif
    if(role!=1)return ESP_ERR_INVALID_ARG;
    if(op==ST_DRIVE && (state&4))return studio_ask(op,d,"Drive 1m?");
    if(op==ST_SWIPE){
        if(!(state&8) || shell.contact || shell.route>SH_QUICK || studio_version()!=studio_get(d) || d[4]>3)
            return ESP_ERR_INVALID_STATE;
        static const unsigned directions[]={EG_INPUT_SWIPE_LEFT,EG_INPUT_SWIPE_RIGHT,EG_INPUT_SWIPE_UP,EG_INPUT_SWIPE_DOWN};
        eg_input_event_t e={.kind=directions[d[4]]};
        shell_services.takeover=NULL;
        shell.contact=2;shell.start_x=shell.w/2;shell.start_y=shell.h/2;
        esp_err_t res=eg_shell_event(&shell,0,&e);
        shell_services.takeover=studio_takeover;desk.frame++;
        return res;
    }
    if(op==34 && studio_get(d)==ui_managers.revision){
        uint8_t value[22];
        const mg_layout_t *l=&ui_managers.live.layout;
        memcpy(value,l->screens,3);value[3]=l->cols;value[4]=l->rows;value[5]=l->list;
        memcpy(value+6,l->controls,12);studio_put(value+18,studio_board());
        if(!studio_tag(value,b))return ESP_FAIL;
        out->length=16;return ESP_OK;
    }
#ifdef EG_GPS
    if(op==ST_CLEAR){hint_clear();return ESP_OK;}
    if(op==ST_HINT){
        gps_point_t point;
        if(d[24] || !eg_gps_manual_point((const char *)d,&point))return ESP_ERR_INVALID_ARG;
        return studio_ask(op,d,"Map hint?");
    }
#endif
    if(op==ST_RULE){
        if(shell_services.battery<0)return ESP_ERR_NOT_SUPPORTED;
        b[0]=shell_services.battery<20;out->length=1;return ESP_OK;
    }
    if(op==ST_RESTORE && studio_get(d)==ui_managers.revision && studio_get(d+22)==studio_board() && studio_valid_tag(d))
        return studio_ask(op,d,"Restore?");
    if(op==ST_LAYOUT || op==ST_LIGHT || op==ST_TOOL || op==ST_ADDON)
        return studio_change(op,d);
    return ESP_ERR_NOT_SUPPORTED;
}
#ifdef EG_STUDIO_RX
bool eg_panel_rx_open(void);
void eg_panel_rx_step(void (*)(char *));
void eg_panel_rx_close(void);
static eg_panel_console_t studio_console;
static void studio_line(char *line)
{
    if(!strncmp(line,"panel ",6)){
        if(!strcmp(line,"panel stop") || !strcmp(line,"panel revoke"))studio_end();
        (void)eg_panel_console_line(line,&studio_console);
    }
}
#endif
static void studio_open(void)
{
    shell_services.writable|=1u<<SH_PANEL;
    shell_services.value[SH_PANEL]=0;
    shell_services.takeover=studio_takeover;
#ifdef EG_STUDIO_RX
    studio_console=(eg_panel_console_t){.server=&management_server,.management=&management,
        .auth=&management_auth,.config=&config};
    (void)eg_panel_rx_open();
#endif
}
static void studio_tick(void)
{
#ifdef EG_STUDIO_RX
    eg_panel_rx_step(studio_line);
#endif
    studio_guard();
#ifdef EG_INSPECTOR
    if(transfer19.handle && studio_due(transfer19.deadline))studio_cleanup();
#endif
    if(!desk.live && !desk.pending && (management.policy.write_groups&
       (EG_MGMT_GROUP(EG_MGMT_PERIPHERALS)|EG_MGMT_GROUP(EG_MGMT_STORAGE))))studio_end();
}
static void studio_close(void)
{
    studio_end();
#ifdef EG_STUDIO_RX
    (void)eg_panel_console_close(&studio_console);
    eg_panel_rx_close();
#endif
}
