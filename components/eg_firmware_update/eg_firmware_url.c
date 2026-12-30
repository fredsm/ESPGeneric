#include <stdbool.h>
#include <stddef.h>
#define EG_FIRMWARE_URL_MAX 220u
#include <string.h>
static bool alnum(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');}
bool eg_firmware_update_url_valid(const char *s)
{
    if(!s)return false;
    size_t n=0;while(n<=EG_FIRMWARE_URL_MAX&&s[n])++n;
    if(n<9||n>EG_FIRMWARE_URL_MAX||memcmp(s,"https://",8))return false;
    size_t i=8,host=i;
    while(i<n&&s[i]!='/'&&s[i]!=':'){
        char c=s[i++];
        if(!alnum(c)&&c!='.'&&c!='-')return false;
    }
    if(i==host||!alnum(s[host])||!alnum(s[i-1]))return false;
    if(i<n&&s[i]==':'){
        unsigned port=0;size_t start=++i;
        while(i<n&&s[i]>='0'&&s[i]<='9'){
            port=port*10u+(unsigned)(s[i++]-'0');if(port>65535)return false;
        }
        if(i==start||!port||(i<n&&s[i]!='/'))return false;
    }
    while(i<n){
        if(s[i++]!='/')return false;
        size_t start=i;
        while(i<n&&s[i]!='/'){
            char c=s[i++];if(!alnum(c)&&c!='.'&&c!='-'&&c!='_'&&c!='~')return false;
        }
        size_t len=i-start;
        if(!len&&i<n)return false;
        if((len==1&&s[start]=='.')||(len==2&&s[start]=='.'&&s[start+1]=='.'))return false;
    }
    return true;
}
