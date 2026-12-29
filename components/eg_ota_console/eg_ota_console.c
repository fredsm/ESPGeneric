#include "eg_ota_console.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
static bool number(const char *p,uint32_t *v)
{
    if(!p||!*p)return false;
    *v=0;do{unsigned d=(unsigned)(*p-'0');if(d>9||*v>(UINT32_MAX-d)/10)return false;*v=*v*10+d;}while(*++p);
    return *v!=0;
}
bool eg_ota_console_line(char *line,eg_management_t *m,const eg_ota_management_t *ota,bool *restart)
{
    if(!line||strncmp(line,"ota",3)||(line[3]&&line[3]!=' '))return false;
    const char *cmd=line[3]?line+4:"help";
    uint8_t p[EG_OTA_MANAGE_COMMAND_BYTES]={0};uint32_t v=0,token=0;
    uint16_t op=EG_MGMT_OP_OTA_COMMAND;size_t n=sizeof(p);
    if(!strcmp(cmd,"help")){puts("ota status | cancel TOKEN | activate TOKEN | accept healthy | reject confirm | restart confirm (then exit)");goto done;}
    if(!strcmp(cmd,"restart confirm")){
        if(restart&&m&&eg_management_quiescent(m)&&m->policy.enabled&&(m->policy.read_groups&EG_MGMT_GROUP(EG_MGMT_OTA))&&eg_ota_manage_restart_ready(ota)){
            *restart=true;puts("Restart armed; type exit to shut down and restart");
        }else puts("Restart unavailable");
        goto done;
    }
    if(!strcmp(cmd,"status")){op=EG_MGMT_OP_OTA_STATUS;n=0;}
    else if(!strncmp(cmd,"cancel ",7)&&number(cmd+7,&v))p[0]=EG_OTA_CMD_CANCEL;
    else if(!strncmp(cmd,"activate ",9)&&number(cmd+9,&v))p[0]=EG_OTA_CMD_ACTIVATE;
    else if(!strcmp(cmd,"accept healthy")){p[0]=EG_OTA_CMD_ACCEPT;v=1;}
    else if(!strcmp(cmd,"reject confirm")){p[0]=EG_OTA_CMD_REJECT;v=1;}
    else {puts("Invalid OTA command; type ota help");goto done;}
    for(unsigned i=0;i<4;++i)p[i+1]=(uint8_t)(v>>(8*i));
    if(!m){puts("OTA management unavailable");goto done;}
    eg_management_policy_t old=m->policy,grant=old;
    const eg_management_operation_t *desc=eg_management_find(m,op);
    eg_management_code_t code=EG_MGMT_DENIED;
    eg_management_result_t result={0};
    if(desc&&desc->group==EG_MGMT_OTA){
        if(n)grant.write_groups|=EG_MGMT_GROUP(EG_MGMT_OTA);
        code=eg_management_set_policy(m,grant);
        if(code==EG_MGMT_OK){
            code=eg_management_submit(m,EG_MGMT_LOCAL,op,p,n,&token);
            if(code==EG_MGMT_OK){
                code=eg_management_pump(m);
                if(!eg_management_query(m,token,&result))code=EG_MGMT_HANDLER_ERROR;
            }
            eg_management_code_t restore=eg_management_set_policy(m,old);
            if(restore!=EG_MGMT_OK)code=restore;
        }
    }
    printf("ota code=%u error=%" PRId32,(unsigned)code,(int32_t)result.handler_error);
    if(code==EG_MGMT_OK&&result.value.length){
        fputs(" data=",stdout);
        for(unsigned i=0;i<result.value.length;++i)printf("%02x",(unsigned)result.value.bytes[i]);
    }
    puts("");
done:
    fputs("> ",stdout);fflush(stdout);return true;
}
