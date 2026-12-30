#include "recovery_request.h"
#include <string.h>
void eg_rec_wipe(void *p,size_t bytes){volatile uint8_t *v=p;while(bytes--)*v++=0;}
bool eg_rec_request_valid(const eg_rec_request_t *r)
{
    if(!r||memcmp(r->magic,"EGN1",4)||!memchr(r->base,0,sizeof(r->base))||
       memcmp(r->manifest,"EGU1",4)||r->manifest[5]!=2)return false;
    return eg_firmware_update_url_valid(r->base);
}
bool eg_rec_wifi_valid(const eg_rec_wifi_t *w)
{
    if(!w||!w->ssid_len||w->ssid_len>sizeof(w->ssid)||w->pass_len<8||w->pass_len>sizeof(w->password))return false;
    for(unsigned i=0;i<sizeof(w->ssid);i++)if((i<w->ssid_len&&!w->ssid[i])||(i>=w->ssid_len&&w->ssid[i]))return false;
    for(unsigned i=0;i<sizeof(w->password);i++)if(i<w->pass_len?(w->password[i]<32||w->password[i]>126):w->password[i]!=0)return false;
    return true;
}
static int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static bool decode(const char **s,uint8_t *out,size_t max,uint8_t *n)
{
    while(**s&&**s!=' '){if(*n>=max)return false;int a=digit(*(*s)++);if(!**s)return false;int b=digit(*(*s)++);if(a<0||b<0)return false;out[(*n)++]=(uint8_t)(a*16+b);}
    return true;
}
bool eg_rec_wifi_parse(const char *s,eg_rec_wifi_t *w)
{
    if(!w)return false;
    memset(w,0,sizeof(*w));
    if(s&&decode(&s,w->ssid,sizeof(w->ssid),&w->ssid_len)&&*s++==' '&&decode(&s,w->password,sizeof(w->password),&w->pass_len)&&!*s&&eg_rec_wifi_valid(w))return true;
    eg_rec_wipe(w,sizeof(*w));return false;
}
