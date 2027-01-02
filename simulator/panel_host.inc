/* Disposable desktop transport. Only the UI loop reads commands and touches
 * shell/manager data. The browser never has access to this pipe. */
#include "eg_panel_access.h"
#include "qrcodegen.h"
#include <openssl/rand.h>
#ifndef _WIN32
#include <unistd.h>
#include <sys/select.h>
#endif
#include <openssl/evp.h>
/* Synthetic local package only. No OTA partition or provisioned keys. */
static unsigned trial19,view_until19,control_until19;
static bool package19(bool damaged){
    char manifest[96];
    int n=snprintf(manifest,sizeof manifest,"panel-demo-v1:%ux%u:%u",shell.w,shell.h,psram);
    EVP_PKEY_CTX *gen=EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519,NULL);
    EVP_PKEY *key=NULL;
    EVP_MD_CTX *sign=EVP_MD_CTX_new(),*verify=EVP_MD_CTX_new();
    unsigned char sig[64];size_t size=sizeof sig;
    bool ok=gen && sign && verify && EVP_PKEY_keygen_init(gen)==1 &&
        EVP_PKEY_keygen(gen,&key)==1 &&
        EVP_DigestSignInit(sign,NULL,NULL,NULL,key)==1 &&
        EVP_DigestSign(sign,sig,&size,(unsigned char *)manifest,n)==1;
    if(damaged)manifest[0]^=1;
    ok=ok && EVP_DigestVerifyInit(verify,NULL,NULL,NULL,key)==1 &&
        EVP_DigestVerify(verify,sig,size,(unsigned char *)manifest,n)==1;
    EVP_MD_CTX_free(sign);EVP_MD_CTX_free(verify);EVP_PKEY_free(key);EVP_PKEY_CTX_free(gen);
    return ok;
}
#include "eg_resource_budget.h"
static unsigned capacity19(unsigned member){
    static const eg_budget_rule_t rules[]={
        {"buffers",32768,524288,1,0,20,0,false},
        {"panel",16384,196608,1,1,70,0,false},
        {"transfer",512,4096,1,2,2,0,false}
    };
    uint64_t base=psram?psram*1048576u:245760u;
    eg_resource_bounds_t parent,child;
    if(eg_budget_bounds(rules,EG_RESOURCE_BYTES,base,0,1,&parent) ||
       eg_budget_bounds(rules+member,EG_RESOURCE_BYTES,parent.target,0,1,&child))return 0;
    return child.target;
}
static unsigned port19,mode19,epoch19,request19,approved19,until19,serial19;
static char ticket19[65],code19[9],question19[36];
static bool auto19,hidden19,network19,connected19;
static unsigned pa(unsigned op,unsigned arg,const char *ticket){
    return eg_panel_access(op,(uint32_t)(now/1000),arg,ticket);
}
static bool privacy19(void){
    return masked || shell.locked || router.modal || eg_shell_private(&shell) ||
           shell.route==SH_RECENT || shell.route==SH_MANAGE;
}
static void cancel19(void){
    request19=approved19=0;question19[0]=0;
}
static void stop19(void){
    trial19=0;pa(P_END,0,NULL);cancel19();epoch19++;serial19++;
    eg_wipe(ticket19,sizeof ticket19);eg_wipe(code19,sizeof code19);
    device.value[SH_PANEL]=0;connected19=false;eg_shell_refresh(&shell);
}
static void guard19(void){
    if(auto19 && management_server.active)return;
    bool hide=privacy19();
    unsigned t=(unsigned)(now/1000);
    if(!port19)return;
    if(connected19 && (shell.sleeping || eg_lock.locked || network19!=!!device.value[SH_WIFI] ||
       !pa(P_REMAIN,0,NULL))){stop19();return;}
    unsigned state=pa(P_STATE,0,NULL);
    if((state&4) && ((int32_t)(view_until19-t)<=0 || device.pressure)){
        pa(P_HIDE,0,NULL);cancel19();serial19++;
    }else if((state&8) && (int32_t)(control_until19-t)<=0){
        pa(P_TAKEOVER,0,NULL);serial19++;
    }
    if(hide && !hidden19){
        pa(P_HIDE,0,NULL);cancel19();serial19++;
        if(*ticket19)stop19();
    }
    if((int32_t)(until19-t)<=0 || pa(P_STATE,0,NULL)==16)cancel19();
    hidden19=hide;
}
void panel_local(unsigned action){
    if(!port19)return;
    guard19();
    if(action==10){stop19();return;}
    if(action==1){pa(P_TAKEOVER,0,NULL);serial19++;return;}
    if(hidden19 || shell.sleeping)return;
    shell.last_input=now;
    if(trial19==1 && (action==30 || action==31)){trial19=action==30?2:3;return;}
    if(action==3 || action==5){
        stop19();
        unsigned char bytes[32];
        if(RAND_bytes(bytes,sizeof bytes)!=1)return;
        for(unsigned j=0;j<32;j++)snprintf(ticket19+2*j,3,"%02x",bytes[j]);
        memcpy(code19,ticket19,8);code19[8]=0;eg_wipe(bytes,sizeof bytes);
        pa(P_ISSUE,action==5,ticket19);
        network19=!!device.value[SH_WIFI];connected19=true;
        device.value[SH_PANEL]=1;eg_shell_refresh(&shell);
    }else if(action==9 && request19){
        approved19=request19;request19=0;question19[0]=0;
    }else if(action==11){
        if(pa(P_STATE,0,NULL)==16)pa(P_RESUME,0,NULL);
        else pa(P_EXTEND,0,NULL);
    }else if(action==12 && !connected19)mode19=(mode19+1)%4;
}
void panel_label(char *out,size_t cap){
    unsigned flags=pa(P_STATE,0,NULL);
    if(*ticket19)snprintf(out,cap,"Pair %s  %us",code19,pa(P_REMAIN,0,NULL)/1000);
    else if(request19)snprintf(out,cap,"F9 %s",question19);
    else if(trial19==1)snprintf(out,cap,"Trial Y keep N undo");
    else if(flags==16)snprintf(out,cap,"Paused / F11 resume");
    else if(flags)snprintf(out,cap,"%s %s / F10 stop",flags&2?"Edit":"View",flags&8?"control":flags&4?"live":"on");
    else snprintf(out,cap,"F3 View F5 Edit %u/%u",mode19&1?60:30,mode19&2?15:5);
}
bool panel_qr(uint8_t *out,size_t n){
    if(!*ticket19 || n<qrcodegen_BUFFER_LEN_FOR_VERSION(7))return false;
    char url[140];uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(7)];
    snprintf(url,sizeof url,"https://127.0.0.1:%u/#%s",port19,ticket19);
    bool ok=qrcodegen_encodeText(url,tmp,out,qrcodegen_Ecc_LOW,1,7,qrcodegen_Mask_AUTO,true);
    eg_wipe(tmp,sizeof tmp);eg_wipe(url,sizeof url);return ok;
}
static void report19(const char *result){
    guard19();
    mg_layout_t *l=&managers.live.layout;
    unsigned state=pa(P_STATE,0,NULL);
    printf("{\"result\":\"%s\",\"epoch\":%u,\"state\":%u,\"seconds\":%u,\"idle\":%u,\"private\":%u,\"serial\":%u,\"approval\":%u",
        result,epoch19,state,pa(P_REMAIN,0,NULL)/1000,pa(P_IDLE,0,NULL)/1000,hidden19,serial19,approved19);
    if(state && state!=16){
        printf(",\"decision\":%u,\"capture\":%u,\"chunk\":%u",trial19,capacity19(1),capacity19(2));
        printf(",\"grants\":[%u,%u,%u],\"drops\":%u,\"queue\":%u,\"addon\":%u",
            eg_private_limit(1),eg_private_limit(0),eg_private_committed(),events.dropped,events.count,
            managers.live.package.active.version);
        printf(",\"width\":%u,\"height\":%u,\"psram\":%u,\"light\":%d,\"battery\":%d,\"wifi\":%d,\"sd\":%d,\"media\":%u,\"pressure\":%u,\"free\":%u,\"largest\":%u,\"revision\":%u,\"packets\":%llu,\"gps\":%u,\"samples\":%u,\"gaps\":%u,\"bytes\":%llu",
            shell.w,shell.h,psram,device.value[SH_LIGHT],device.battery,device.value[SH_WIFI],!!media,media19,device.pressure,
            device.pressure?8192:196608,device.pressure?256:65536,managers.revision,packets,eg_gps.fresh,eg_gps.saved,eg_gps.gaps,transferred);
        printf(",\"layout\":[%u,%u,%u,%u,%u,%u],\"controls\":[",l->screens[0],l->screens[1],l->screens[2],l->cols,l->rows,l->list);
        for(unsigned i=0;i<12;i++)printf("%s%u",i?",":"",l->controls[i]);
        printf("],\"route\":\"%s\",\"disabled\":[",hidden19?"Private":routes[shell.route]);
        for(unsigned i=1;i<=13;i++)printf("%s%u",i>1?",":"",eg_managers_disabled(&managers.live.policy,i));
        printf("]");
    }
    puts("}");fflush(stdout);
}
static void command19(char *line){
    unsigned a=0,b=0,t=0;char op[24]={0},arg[129]={0};
    sscanf(line,"%23s %u %u %128s",op,&a,&b,arg);
    guard19();
#define OP(x) (!strcmp(op,x))
#define DONE(x) do{report19(x);return;}while(0)
    if(OP("native") && auto19){native_wire(a,arg);return;}
    if(OP("status"))DONE("ok");
    if(OP("local") && auto19){
        if(a==40)native_fixture();
        else if(a==41){if(studio_local())DONE("denied");}
        else if(a==42){studio_close();assert(!eg_management_shutdown(&management));}
        else if(a==43)studio_takeover();
        else if(a==20)inject(b);
        else if(a==21)advance(b);
        else if(a==22){if(router.modal)eg_keyboard_modal_close(&modal);else demo_editor(true);advance(5);}
        else if(a==23){now+=(uint64_t)b*1000;shell.last_input=now;}
        else if(a==24){managers.revision++;}
        else if(a==25){
            gps_scenario(2);eg_shell_home(&shell);swipe('u');pick(69);pick(85);
            pick(100);pick(100);pick(100);pick(97);advance(1200);eg_shell_home(&shell);
        }
        else if(a==26)advance(100);
        else panel_local(a);
        paint();
        if((a==3 || a==5) && *ticket19){printf("{\"code\":\"%s\"}\n",code19);fflush(stdout);return;}
        DONE("ok");
    }
    if(OP("pair")){
        if(hidden19 || !*ticket19 || !pa(P_PAIR,mode19,!strcmp(arg,code19)?ticket19:arg))DONE("denied");
        eg_wipe(ticket19,sizeof ticket19);eg_wipe(code19,sizeof code19);serial19++;
        DONE("ok");
    }
    if(a!=epoch19)DONE("expired");
    if(OP("stop")){stop19();DONE("ok");}
    if(!pa(P_READ,0,NULL))DONE("expired");
    if(OP("release")){pa(P_HIDE,0,NULL);cancel19();DONE("ok");}
    if(hidden19)DONE("private");
    if(OP("frame")){
        if(!(pa(P_STATE,0,NULL)&4) || device.pressure)DONE("denied");
        paint();guard19();if(hidden19 || !(pa(P_STATE,0,NULL)&4))DONE("private");
        unsigned scale=1;
        unsigned limit=capacity19(1)/2;
        if(!limit)DONE("denied");
        while((shell.w/scale)*(shell.h/scale)>limit)scale++;
        /* The loopback broker computes changed regions for the browser. */
        unsigned w=shell.w/scale,h=shell.h/scale;
        printf("{\"result\":\"ok\",\"width\":%u,\"height\":%u,\"serial\":%u,\"frame\":\"",w,h,serial19);
        static const char hex[]="0123456789abcdef";
        char row[4096];
        for(unsigned y=0;y<h;y++){
            for(unsigned x=0;x<w;x++){
                uint16_t color=pixels[y*scale*shell.w+x*scale];
                for(unsigned j=0;j<4;j++)row[x*4+j]=hex[(color>>(12-4*j))&15];
            }
            fwrite(row,4,w,stdout);
        }
        eg_wipe(row,sizeof row);puts("\"}");fflush(stdout);return;
    }
    if(!pa(P_ACTIVITY,0,NULL))DONE("expired");
    if(OP("ask")){
        if(!b || request19 || approved19 || strlen(arg)>22)DONE("busy");
        request19=b;until19=(unsigned)(now/1000)+30000;
        strcpy(question19,arg);DONE("ok");
    }
    if(OP("cancel")){cancel19();DONE("ok");}
    if(OP("view") && approved19 && b==approved19){cancel19();view_until19=(unsigned)(now/1000)+120000;pa(P_VIEW,0,NULL);DONE("ok");}
    if(!pa(P_MANAGER,0,NULL))DONE("denied");
    if(OP("package")){
        if(trial19==1 || strcmp(arg,"signed-demo") || !package19(false) || package19(true))DONE("rejected");
        DONE("ok");
    }
    if(OP("approve") && approved19 && b==approved19){
        cancel19();
        if(!strcmp(arg,"addon") && (managers.editing || eg_managers_inspect(&managers)!=ESP_OK))DONE("incompatible");
        if(!strcmp(arg,"update"))trial19=1;
        if(!strcmp(arg,"control")){
            if(!pa(P_CONTROL,0,NULL))DONE("denied");
            control_until19=(unsigned)(now/1000)+60000;
        }
        DONE("ok");
    }
    if(OP("gesture")){
        if(!(pa(P_STATE,0,NULL)&8) || b!=serial19 || shell.contact || shell.route>SH_QUICK || strlen(arg)!=1 || !strchr("udlr",arg[0]))DONE("stale");
        swipe(arg[0]);serial19++;paint();guard19();DONE("ok");
    }
    if(OP("touch"))DONE("ok");
    if(OP("stats"))DONE("ok");
    if(b!=managers.revision || managers.editing || device.pressure)DONE("stale");
    unsigned scope=OP("light")?MG_DISPLAY:OP("layout")?MG_LAYOUT:OP("policy")?MG_POLICY:MG_COUNT;
    if(scope==MG_COUNT)DONE("unsupported");
    eg_managers_begin(&managers,scope);
    bool valid=false;
    if(scope==MG_DISPLAY && sscanf(arg,"%u",&t)==1 && t<=100){
        managers.draft.display.brightness=t;
        managers.draft.display.timeout=device.value[SH_TIMEOUT];valid=true;
    }else if(scope==MG_POLICY && sscanf(arg,"%u",&t)==1 && t>=1 && t<=3)valid=eg_managers_toggle(&managers,t);
    else if(scope==MG_LAYOUT && strlen(arg)==18){
        mg_layout_t *l=&managers.draft.layout;
        valid=true;l->count=3;
        for(unsigned i=0;i<18;i++){
            if(!isxdigit((unsigned char)arg[i])){valid=false;break;}
            unsigned val=isdigit((unsigned char)arg[i])?arg[i]-'0':arg[i]-'a'+10;
            if(i<3)l->screens[i]=val;
            else if(i==3)l->cols=val;
            else if(i==4)l->rows=val;
            else if(i==5)l->list=val;
            else l->controls[i-6]=val;
        }
    }
    if(!valid || eg_managers_commit(&managers,b,true)){eg_managers_cancel(&managers);DONE("rejected");}
    advance(1);paint();serial19++;DONE("ok");
#undef DONE
#undef OP
}
bool panel_running(void){return port19!=0;}
void panel_poll(void){
    if(!port19)return;
    guard19();
#ifdef _WIN32
    DWORD n=0;if(!PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE),NULL,0,NULL,&n,NULL) || !n)return;
#else
    fd_set set;FD_ZERO(&set);FD_SET(0,&set);struct timeval timeout={0,0};
    if(select(1,&set,NULL,NULL,&timeout)<=0)return;
#endif
    char cmd[256];
    if(fgets(cmd,sizeof cmd,stdin)){command19(cmd);eg_wipe(cmd,sizeof cmd);}
}
