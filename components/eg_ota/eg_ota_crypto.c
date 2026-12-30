#include "eg_ota_crypto.h"
#include "sdkconfig.h"
#if defined(EG_DISCOVERY_ONLY) && !defined(CONFIG_EG_OTA_TRUST_KEY_HEX)
#define CONFIG_EG_OTA_TRUST_KEY_HEX CONFIG_EG_SINGLE_TRUST_KEY_HEX
#endif
#include "mbedtls/ecdsa.h"
#include "mbedtls/sha256.h"
#include <string.h>

static int nibble(char c)
{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
/* Separate function avoids parsing ASN.1/PEM or linking TLS/PK/X.509.
 * The public point and fixed raw signature are bounded; mbedTLS owns and
 * frees temporary group/point/MPI allocations on all exit paths. */
static esp_err_t verify(const char *key,const uint8_t *message,size_t length,const uint8_t signature[64])
{
    if(strlen(key)!=130)return ESP_ERR_NOT_SUPPORTED;
    uint8_t point[65],hash[32];
    for(size_t i=0;i<sizeof(point);++i){
        int a=nibble(key[2*i]),b=nibble(key[2*i+1]);
        if(a<0||b<0)return ESP_ERR_INVALID_ARG;
        point[i]=(uint8_t)((a<<4)|b);
    }
    if(point[0]!=4)return ESP_ERR_INVALID_ARG;
    if(mbedtls_sha256(message,length,hash,0))return ESP_FAIL;
    mbedtls_ecp_group group;mbedtls_ecp_point q;mbedtls_mpi r,s;
    mbedtls_ecp_group_init(&group);mbedtls_ecp_point_init(&q);
    mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);
    int err=mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1);
    if(!err)err=mbedtls_ecp_point_read_binary(&group,&q,point,sizeof(point));
    if(!err)err=mbedtls_ecp_check_pubkey(&group,&q);
    if(!err)err=mbedtls_mpi_read_binary(&r,signature,32);
    if(!err)err=mbedtls_mpi_read_binary(&s,signature+32,32);
    if(!err)err=mbedtls_ecdsa_verify(&group,hash,sizeof(hash),&q,&r,&s);
    mbedtls_mpi_free(&s);mbedtls_mpi_free(&r);
    mbedtls_ecp_point_free(&q);mbedtls_ecp_group_free(&group);
    return err?ESP_ERR_INVALID_CRC:ESP_OK;
}
/* Keep a real crypto link on unprovisioned native CI builds as well.
 * Volatile read prevents constant-folding empty default anchor, not mutation. */
static const char *const volatile trusted_key=CONFIG_EG_OTA_TRUST_KEY_HEX;
esp_err_t eg_ota_verify_signature(const uint8_t *message,size_t length,const uint8_t signature[64])
{
    if(!message||!signature)return ESP_ERR_INVALID_ARG;
    return verify(trusted_key,message,length,signature);
}
