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
    static eg_capabilities_t owner_caps;
    static unsigned studio_roles[4]={0,1,2,3};
#define EG_BUILD_HAS_STORAGE 1
#define STUDIO_OP(i,n,g,a) {.id=30+i,.name=n,.group=g,.access=a,.request_size=64,.response_max=64,.handle=studio_request,.context=&studio_roles[i]}
    static const eg_management_operation_t catalog[]={
#include "studio_ops.inc"
    };
#undef STUDIO_OP
#undef EG_BUILD_HAS_STORAGE
    assert(eg_capabilities_init(&owner_caps,0,0,EG_CAP_MANAGEMENT));
    assert(!eg_management_init(&management,catalog,sizeof catalog/sizeof *catalog,&owner_caps,NULL));
    eg_management_policy_t policy={.enabled=true,.read_groups=EG_MGMT_GROUP(EG_MGMT_PERIPHERALS)};
    assert(!eg_management_set_policy(&management,policy));
    uint8_t frame[65]={0};
    uint32_t token;
    assert(eg_management_submit(&management,EG_MGMT_REMOTE,30,frame,64,&token)==EG_MGMT_DENIED);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,30,frame,63,&token)==EG_MGMT_INVALID);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,30,frame,65,&token)==EG_MGMT_INVALID);
    for(unsigned id=31;id<=33;id++)
        assert(eg_management_submit(&management,EG_MGMT_LOCAL,id,frame,64,&token)==EG_MGMT_DENIED);
    policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_STORAGE);
    assert(!eg_management_set_policy(&management,policy));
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
    /* Simulated authentication ends here. Use the real admission and pump path. */
    uint32_t token;
    eg_management_result_t result;
    int err=eg_management_submit(&management,EG_MGMT_LOCAL,30+role,in,sizeof in,&token);
    if(!err){
        err=eg_management_pump(&management);
        assert(eg_management_query(&management,token,&result) && result.state==EG_MGMT_COMPLETE);
        if(!err)out=result.value;
    }
    printf("{\"result\":\"%s\",\"bytes\":\"",err?"denied":"ok");
    for(unsigned j=0;j<out.length;j++)printf("%02x",out.bytes[j]);
    puts("\"}");fflush(stdout);
}
