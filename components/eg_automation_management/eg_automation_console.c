#include "eg_automation_management.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
static char *word(char **p)
{
    char *s=*p;if(!s||!*s)return NULL;
    char *end=strchr(s,' ');if(end){*end=0;*p=end+1;}else *p=NULL;return s;
}
static bool number(const char *s,uint32_t *out)
{
    if(!s||!*s)return false;
    uint32_t v=0;
    do{unsigned d=(unsigned)(*s-'0');if(d>9||v>(UINT32_MAX-d)/10)return false;v=v*10+d;}while(*++s);
    *out=v;return true;
}
static void put(uint8_t *p,uint32_t v,unsigned n)
{for(unsigned i=0;i<n;++i)p[i]=(uint8_t)(v>>(8*i));}
static bool idword(char **s,uint32_t *id)
{return number(word(s),id)&&*id&&*id<=UINT16_MAX;}
static void request(eg_management_t *m,uint16_t op,const uint8_t *p,size_t n)
{
    const eg_management_operation_t *desc=eg_management_find(m,op);
    eg_management_result_t r={0};eg_management_code_t code=EG_MGMT_NOT_FOUND;
    if(desc&&desc->group==EG_MGMT_AUTOMATION){
        eg_management_policy_t prior=m->policy,grant=prior;
        /* Physical command explicitly authorizes exactly this synchronous
         * local operation. The remote credential mask cannot include it. */
        if(desc->access==EG_MGMT_WRITE)grant.write_groups|=EG_MGMT_GROUP(EG_MGMT_AUTOMATION);
        code=eg_management_set_policy(m,grant);
        if(code==EG_MGMT_OK){
            uint32_t token;
            code=eg_management_submit(m,EG_MGMT_LOCAL,op,p,n,&token);
            if(code==EG_MGMT_OK){
                code=eg_management_pump(m);
                if(!eg_management_query(m,token,&r))code=EG_MGMT_HANDLER_ERROR;
            }
            eg_management_code_t restore=eg_management_set_policy(m,prior);
            if(restore!=EG_MGMT_OK)code=restore;
        }
    }
    printf("automation code=%u error=%" PRId32,(unsigned)code,(int32_t)r.handler_error);
    if(code==EG_MGMT_OK&&r.value.length){
        fputs(" data=",stdout);
        for(unsigned i=0;i<r.value.length;++i)printf("%02x",(unsigned)r.value.bytes[i]);
    }
    puts("");
}
bool eg_automation_console_line(char *line,eg_management_t *m)
{
    if(!line||strncmp(line,"auto",4)||(line[4]&&line[4]!=' '))return false;
    char *cursor=line;(void)word(&cursor);
    char *cmd=word(&cursor);
    uint8_t p[EG_AUTO_META_BYTES]={0};uint32_t id=0,val=0;uint16_t op=EG_MGMT_OP_AUTO_COMMAND;
    size_t n=EG_AUTO_COMMAND_BYTES;
    if(!cmd||!strcmp(cmd,"help")){
        puts("auto list | status ID | rule ID | on | off | enable ID | disable ID | run ID | cancel TOKEN | remove ID | save | ref ID 0-2 | add ID TOOL TRIGGER DELAY PERIOD [ARG0] [ARG1]");
        goto done;
    }
    if(!strcmp(cmd,"list")||!strcmp(cmd,"status")||!strcmp(cmd,"rule")||!strcmp(cmd,"text")){
        op=EG_MGMT_OP_AUTO_READ;n=3;
        if(strcmp(cmd,"list")){
            if(!idword(&cursor,&id))goto bad;
            p[0]=!strcmp(cmd,"status")?EG_AUTO_READ_STATUS:!strcmp(cmd,"rule")?EG_AUTO_READ_RULE:EG_AUTO_READ_TEXT;
            put(p+1,id,2);
        }
    }else if(!strcmp(cmd,"on")||!strcmp(cmd,"off")){
        p[0]=EG_AUTO_CMD_GLOBAL;put(p+3,!strcmp(cmd,"on"),4);
    }else if(!strcmp(cmd,"save")){op=EG_MGMT_OP_AUTO_SAVE;n=0;}
    else if(!strcmp(cmd,"ref")){
        op=EG_MGMT_OP_AUTO_REFERENCE;n=3;
        if(!idword(&cursor,&id)||!number(word(&cursor),&val)||val>2)goto bad;
        put(p,id,2);p[2]=(uint8_t)val;
    }else if(!strcmp(cmd,"add")){
        uint32_t tool,trigger,delay,period;
        if(!idword(&cursor,&id)||!idword(&cursor,&tool)||!number(word(&cursor),&trigger)||trigger>EG_AUTOMATION_INTERVAL||
           !number(word(&cursor),&delay)||!number(word(&cursor),&period))goto bad;
        op=EG_MGMT_OP_AUTO_PUT;n=EG_AUTO_META_BYTES;
        put(p,id,2);put(p+2,tool,2);p[8]=(uint8_t)trigger;
        put(p+16,delay,4);put(p+20,period,4);memcpy(p+40,"Automation",11);
        char *a;
        while((a=word(&cursor))){
            if(p[10]>=EG_TOOL_ARG_LIMIT||!number(a,&val))goto bad;
            put(p+32+4*p[10]++,val,4);
        }
    }else if(!strcmp(cmd,"cancel")){
        if(!number(word(&cursor),&val)||!val)goto bad;
        p[0]=EG_AUTO_CMD_CANCEL;put(p+3,val,4);
    }else{
        if(!idword(&cursor,&id))goto bad;
        if(!strcmp(cmd,"enable")||!strcmp(cmd,"disable")){p[0]=EG_AUTO_CMD_ENABLE;put(p+3,!strcmp(cmd,"enable"),4);}
        else if(!strcmp(cmd,"run"))p[0]=EG_AUTO_CMD_ARM;
        else if(!strcmp(cmd,"remove"))p[0]=EG_AUTO_CMD_REMOVE;
        else goto bad;
        put(p+1,id,2);
    }
    if(cursor)goto bad;
    request(m,op,p,n);goto done;
bad:
    puts("Invalid automation command; type auto help");
done:
    fputs("> ",stdout);fflush(stdout);return true;
}
