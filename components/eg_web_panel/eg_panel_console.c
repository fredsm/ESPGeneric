#include "eg_panel_console.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <inttypes.h>

#define ID_LIMIT 4096
static void wipe(void *p,size_t n)
{volatile uint8_t *v=p;while(n--)*v++=0;}
static void clear_token(eg_panel_console_t *p)
{wipe(p->token,sizeof(p->token));p->token_parts=0;}
static void clear_identity(eg_panel_console_t *p)
{
    if(p->https){wipe(p->https,sizeof(*p->https)+p->cert_len+p->key_len);free(p->https);}
    p->https=NULL;p->cert_len=p->key_len=p->cert_used=p->key_used=0;p->started=false;
}
static bool idle(const eg_panel_console_t *p)
{return p->server&&eg_server_sleep_quiescent(p->server)&&!p->started;}
static uint8_t *cert(eg_panel_console_t *p){return (uint8_t *)(p->https+1);}
static char *word(char **p)
{
    char *s=*p;if(!s||!*s)return NULL;
    char *e=strchr(s,' ');if(e){*e=0;*p=e+1;}else *p=NULL;
    return s;
}
static bool number(const char *s,uint16_t *n)
{
    unsigned v=0;if(!s||!*s)return false;
    for(;*s;++s){if(*s<'0'||*s>'9')return false;v=v*10+(unsigned)(*s-'0');if(v>ID_LIMIT)return false;}
    if(!v)return false;
    *n=(uint16_t)v;return true;
}
static int digit(char c)
{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
static size_t unhex(const char *s,uint8_t *out,size_t cap)
{
    if(!s)return 0;
    size_t n=strlen(s);
    if(!n||(n&1)||n/2>cap)return 0;
    for(size_t i=0;i<n;++i)if(digit(s[i])<0)return 0;
    for(size_t i=0;i<n/2;++i)out[i]=(uint8_t)((digit(s[2*i])<<4)|digit(s[2*i+1]));
    return n/2;
}
static void report(eg_panel_console_t *p)
{
    const uint8_t *ip=(const uint8_t *)&p->server->ip;
    printf("Panel active=%u quarantined=%u cert=%u/%u key=%u/%u auth=%u IP=%u.%u.%u.%u error=%" PRId32 "\n",
        (unsigned)p->server->active,(unsigned)p->server->quarantined,(unsigned)p->cert_used,(unsigned)p->cert_len,
        (unsigned)p->key_used,(unsigned)p->key_len,(unsigned)p->auth->store.status,
        (unsigned)ip[0],(unsigned)ip[1],(unsigned)ip[2],(unsigned)ip[3],(int32_t)p->server->error);
}
esp_err_t eg_panel_console_close(eg_panel_console_t *p)
{
    if(!p)return ESP_ERR_INVALID_ARG;
    clear_token(p);
    if(p->started){
        if(p->server->quarantined)return ESP_ERR_INVALID_STATE;
        if(p->server->active){esp_err_t e=eg_server_stop(p->server);if(e)return e;}
    }
    clear_identity(p);return ESP_OK;
}
uint32_t eg_panel_console_wait(eg_panel_console_t *p)
{
    if(!p||!p->started)return UINT32_MAX;
    if(p->server->active)(void)eg_server_pump(p->server);
    if(!p->server->active){
        if(!p->server->quarantined)clear_identity(p);
        return UINT32_MAX;
    }
    return 10;
}
bool eg_panel_console_line(char *line,eg_panel_console_t *p)
{
    if(!line||strncmp(line,"panel",5)||(line[5]&&line[5]!=' '))return false;
    size_t length=strlen(line);char *cursor=line,*action=NULL,*arg=NULL,*b=NULL;
    (void)word(&cursor);action=word(&cursor);arg=word(&cursor);b=word(&cursor);
    esp_err_t error=ESP_ERR_INVALID_ARG;
    if(!p||!p->server||!p->server->initialized||!p->management||!p->management->initialized||
       !p->auth||!p->auth->initialized){error=ESP_ERR_INVALID_STATE;goto done;}
    if(!action||cursor){if(action&&!strncmp(action,"token",5))clear_token(p);goto done;}
    if(!strcmp(action,"status")&&!arg){report(p);error=ESP_OK;goto done;}
    if(!strcmp(action,"stop")&&!arg){error=eg_panel_console_close(p);goto done;}
    if(!idle(p)){error=ESP_ERR_INVALID_STATE;goto done;}
    if(!strcmp(action,"clear")&&!arg){clear_identity(p);clear_token(p);error=ESP_OK;}
    else if(!strcmp(action,"begin")){
        uint16_t cl,kl;
        if(!number(arg,&cl)||!number(b,&kl))goto done;
        clear_identity(p);
        p->https=calloc(1,sizeof(*p->https)+(size_t)cl+kl);
        if(!p->https){error=ESP_ERR_NO_MEM;goto done;}
        p->cert_len=cl;p->key_len=kl;error=ESP_OK;
    }else if((!strcmp(action,"cert")||!strcmp(action,"key"))&&arg&&!b&&p->https){
        bool key=!strcmp(action,"key");
        uint16_t *used=key?&p->key_used:&p->cert_used, total=key?p->key_len:p->cert_len;
        uint8_t *dst=cert(p)+(key?p->cert_len:0);
        size_t n=strlen(arg)<=48?unhex(arg,dst+*used,total-*used):0;
        if(n){*used+=(uint16_t)n;error=ESP_OK;}
    }else if(!strcmp(action,"token1")||!strcmp(action,"token2")){
        bool second=!strcmp(action,"token2");
        if(!second)clear_token(p);
        if(!arg||b||strlen(arg)!=32||(second&&p->token_parts!=1)||
           unhex(arg,p->token+(second?16:0),16)!=16){clear_token(p);goto done;}
        p->token_parts=second?2:1;error=ESP_OK;
    }else if(!strcmp(action,"provision")&&!arg){
        if(p->token_parts!=2){clear_token(p);goto done;}
        uint16_t groups=p->management->policy.read_groups&
            (EG_MGMT_GROUP(EG_MGMT_SYSTEM)|EG_MGMT_GROUP(EG_MGMT_CONFIG));
        eg_config_save_result_t r=eg_management_auth_provision(p->auth,p->management,p->config,
            p->token,sizeof(p->token),groups,0);
        clear_token(p);printf("Provision result=%u\n",(unsigned)r);
        error=(r==EG_SAVE_OK||r==EG_SAVE_UNCHANGED)?ESP_OK:ESP_FAIL;
    }else if(!strcmp(action,"revoke")&&!arg){
        clear_token(p);
        eg_config_save_result_t r=eg_management_auth_revoke(p->auth,p->management,p->config);
        printf("Revoke result=%u\n",(unsigned)r);error=(r==EG_SAVE_OK||r==EG_SAVE_UNCHANGED)?ESP_OK:ESP_FAIL;
    }else if(!strcmp(action,"start")&&arg&&!b&&p->https&&p->cert_used==p->cert_len&&p->key_used==p->key_len){
        unsigned kind=!strcmp(arg,"sta")?EG_CONN_STA:!strcmp(arg,"ap")?EG_CONN_AP:
            !strcmp(arg,"eth")?EG_CONN_ETHERNET:EG_CONN_KIND_COUNT;
        if(kind==EG_CONN_KIND_COUNT)goto done;
        clear_token(p);
        /* Existing connection owner must already have enabled the link. */
        error=eg_net_pump(p->server->network,0);
        if(error)goto done;
        eg_https_identity_t id={.certificate=cert(p),.key=cert(p)+p->cert_len,
            .certificate_len=p->cert_len,.key_len=p->key_len};
        error=eg_web_panel_start(p->server,p->https,kind,443,p->management,p->auth,&id);
        p->started=error==ESP_OK||p->server->quarantined;
        if(error&&!p->started)clear_identity(p);
        if(!error)report(p);
    }
done:
    wipe(line,length);
    printf("Panel result=%" PRId32 "\n> ",(int32_t)error);fflush(stdout);return true;
}
