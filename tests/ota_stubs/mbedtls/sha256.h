#pragma once
#include <stddef.h>
#include <openssl/evp.h>
#ifdef EG_SERVICES_TEST
static inline int mbedtls_sha256(const unsigned char *in,size_t n,unsigned char *out,int mode)
{return mode || EVP_Digest(in,n,out,NULL,EVP_sha256(),NULL)!=1;}
#endif
typedef struct {EVP_MD_CTX *ctx;} mbedtls_sha256_context;
static inline void mbedtls_sha256_init(mbedtls_sha256_context *c){c->ctx=NULL;}
static inline void mbedtls_sha256_free(mbedtls_sha256_context *c){EVP_MD_CTX_free(c->ctx);c->ctx=NULL;}
static inline int mbedtls_sha256_starts(mbedtls_sha256_context *c,int is224)
{c->ctx=EVP_MD_CTX_new();return !c->ctx||is224||EVP_DigestInit_ex(c->ctx,EVP_sha256(),NULL)!=1;}
static inline int mbedtls_sha256_update(mbedtls_sha256_context *c,const unsigned char *p,size_t n)
{return EVP_DigestUpdate(c->ctx,p,n)!=1;}
static inline int mbedtls_sha256_finish(mbedtls_sha256_context *c,unsigned char *hash)
{unsigned n=0;return EVP_DigestFinal_ex(c->ctx,hash,&n)!=1||n!=32;}
