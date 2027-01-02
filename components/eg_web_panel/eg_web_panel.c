#include "eg_web_panel.h"
#ifdef EG_PANEL_STUDIO
extern const uint8_t page_start[] asm("_binary_studio_html_start");
extern const uint8_t page_end[] asm("_binary_studio_html_end");
#include "studio_csp.h"
#elif defined(EG_PANEL_OTA)
extern const uint8_t page_start[] asm("_binary_panel_ota_html_start");
extern const uint8_t page_end[] asm("_binary_panel_ota_html_end");
static const char csp[]="default-src 'none'; script-src 'sha256-kVITDWFAXmAeHY3UYgGcuYvM4hi03mbp7E0dzkbvHqA='; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'";
#else
extern const uint8_t page_start[] asm("_binary_panel_html_start");
extern const uint8_t page_end[] asm("_binary_panel_html_end");
static const char csp[]="default-src 'none'; script-src 'sha256-bIvuKRn8SNAeiu0hrTjr/onnjxUpz2dEMVdoZgUpM4U='; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'";
#endif
static esp_err_t page(httpd_req_t *r)
{
    if(!eg_http_local_address(r->user_ctx,r))return ESP_FAIL;
    if(r->content_len||httpd_req_get_hdr_value_len(r,"Transfer-Encoding"))
        return eg_http_reply(r,"400 Bad Request","text/plain","",0);
    if(httpd_resp_set_hdr(r,"Content-Security-Policy",csp)!=ESP_OK||
       httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff")!=ESP_OK)return ESP_FAIL;
    return eg_http_reply(r,"200 OK","text/html; charset=utf-8",page_start,(size_t)(page_end-page_start)-1);
}
static esp_err_t register_page(eg_server_t *s)
{
    const httpd_uri_t uri={.uri="/",.method=HTTP_GET,.handler=page,.user_ctx=s};
    return httpd_register_uri_handler(s->handle,&uri);
}
esp_err_t eg_web_panel_start(eg_server_t *s,eg_https_t *h,unsigned kind,uint16_t port,
    eg_management_t *m,eg_management_auth_t *a,const eg_https_identity_t *id)
{return eg_server_https_start_route(s,h,kind,port,m,a,id,register_page);}
