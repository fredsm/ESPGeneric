/* Catima v2 / flat CSV field mapping from Callisto idwallet.cpp. */
#include "eg_wallet.h"
#include <string.h>
#include <ctype.h>
static int split(char **cursor,char **values){
    char *p=*cursor,*dst=p;
    int count=0;
    if(!*p)return 0;
    for(;;){
        if(count==32)return -1;
        values[count++]=dst;
        if(*p=='"'){
            p++;
            while(*p){
                if(*p=='"'){if(p[1]!='"')break;p++;}
                *dst++=*p++;
            }
            if(*p!='"')return -1;
            p++;
        }else{
            while(*p && *p!=',' && *p!='\n' && *p!='\r'){
                if(*p=='"')return -1;
                *dst++=*p++;
            }
        }
        char c=*p;if(c)p++;
        *dst++=0;
        if(c==',')continue;
        if(c=='\r' && *p=='\n')p++;
        if(c && c!='\r' && c!='\n')return -1;
        *cursor=p;return count;
    }
}
static int hexval(unsigned char c){
    if(isdigit(c))return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    return -1;
}
static bool field(char *out,size_t max,const char *v){
    if(strlen(v)>=max)return false;
    strcpy(out,v);return true;
}
int eg_catima(char *text,eg_record_t *rows,unsigned cap,unsigned *skipped){
    char *head[32],*v[32];int n;
    if(!text || !rows || !skipped)return -1;
    *skipped=0;
    if(!strncmp(text,"\xef\xbb\xbf",3))text+=3;
    do{
        n=split(&text,head);if(n<=0)return -1;
        unsigned mask=0;
        for(int j=0;j<n;j++){
            if(!strcmp(head[j],"store"))mask|=1;
            if(!strcmp(head[j],"cardid"))mask|=2;
        }
        if(mask==3)break;
    }while(1);
    for(int j=0;j<n;j++)for(int k=0;k<j;k++)if(!strcmp(head[j],head[k]))return -1;
    unsigned count=0;
    for(;;){
        int got=split(&text,v);
        if(!got || (got==1 && !v[0][0]))break;
        if(got!=n)return -1;
        if(count==cap){(*skipped)++;continue;}
        eg_record_t *r=rows+count;
        memset(r,0,sizeof(*r));r->private_card=1;
        bool ok=true;
        for(int j=0;j<n;j++){
            const char *k=head[j],*a=v[j];
            if(!*a)continue;
#define COPY(key,member) if(!strcmp(k,key)){if(!field(r->member,sizeof r->member,a))ok=false;continue;}
            COPY("store",name)
            COPY("cardid",user)
            COPY("barcodeid",value)
            COPY("note",note)
            COPY("expiry",expiry)
#undef COPY
            if(!strcmp(k,"starstatus"))r->favorite=!strcmp(a,"1") || !strcmp(a,"true");
            if(!strcmp(k,"barcodeencoding")){
                r->encoding=!strcmp(a,"US-ASCII");
                if(!r->encoding && strcmp(a,"UTF-8"))ok=false;
            }
            if(!strcmp(k,"barcodetype")){
                unsigned t=0;while(t<14 && strcmp(eg_formats[t],a))t++;
                if(t==14)ok=false;else r->kind=t;
            }
            if(!strcmp(k,"front") || !strcmp(k,"back")){
                if(strlen(a)!=384){ok=false;continue;}
                unsigned side=k[0]=='b';r->reserved[side]=1;
                for(unsigned x=0;x<192;x++){
                    int hi=hexval(a[2*x]),lo=hexval(a[2*x+1]);
                    if(hi<0 || lo<0){ok=false;break;}
                    r->preview[side][x]=(uint8_t)(hi*16+lo);
                }
            }
        }
        if(!r->value[0])strcpy(r->value,r->user);
        if(!ok || !r->name[0] || !r->user[0])(*skipped)++;
        else count++;
    }
    return (int)count;
}
