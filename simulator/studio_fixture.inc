/* Drive the same native owner with synthetic hardware and in-memory volumes. */
#include "eg_management.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include "eg_panel_access.h"
static struct {bool active;unsigned generation,ip;} management_server;
static struct {struct {struct {uint16_t write_groups;uint8_t digest[32];} value;} store;} management_auth;
static eg_management_t management;
#define shell_services device
#define ui_managers managers
#define storage volumes
#define inspector_grant sim_grant
#define eg_system_uptime_us() now
#define EG_STUDIO_HOST 1
typedef EVP_MD_CTX *mbedtls_sha256_context;
static void mbedtls_sha256_init(EVP_MD_CTX **ctx){*ctx=EVP_MD_CTX_new();}
static void mbedtls_sha256_free(EVP_MD_CTX **ctx){EVP_MD_CTX_free(*ctx);}
static int mbedtls_sha256_starts(EVP_MD_CTX **ctx,int mode){return !*ctx || mode || !EVP_DigestInit_ex(*ctx,EVP_sha256(),NULL);}
static int mbedtls_sha256_update(EVP_MD_CTX **ctx,const void *p,size_t n){return !EVP_DigestUpdate(*ctx,p,n);}
static int mbedtls_sha256_finish(EVP_MD_CTX **ctx,uint8_t *b){return !EVP_DigestFinal_ex(*ctx,b,NULL);}
#include "studio.inc"
#undef eg_system_uptime_us
#undef storage
#undef ui_managers
#undef shell_services
#undef inspector_grant
static void native_fixture(void)
{
    management.initialized=true;
    management.policy.read_groups=255;
    management_auth.store.value.write_groups=255;
    management_server.active=true;
    studio_open();
}
static void native_wire(unsigned role,const char *hex)
{
    uint8_t in[64];
    eg_management_value_t out={0};
    if(role>=4 || strlen(hex)!=128)exit(4);
    for(unsigned i=0;i<64;i++)if(sscanf(hex+2*i,"%2hhx",in+i)!=1)exit(4);
    studio_tick();
    unsigned bit=EG_MGMT_GROUP(role<2?EG_MGMT_PERIPHERALS:EG_MGMT_STORAGE);
    int err=(role&1) && !(management.policy.write_groups&bit)?ESP_FAIL:studio_request(&role,in,64,&out);
    printf("{\"result\":\"%s\",\"bytes\":\"",err?"denied":"ok");
    for(unsigned j=0;j<out.length;j++)printf("%02x",out.bytes[j]);
    puts("\"}");fflush(stdout);
}
