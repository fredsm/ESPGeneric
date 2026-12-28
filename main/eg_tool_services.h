#pragma once
/* Composition-local scope adapter. No optional service dependency lands
 * in eg_tools itself. Only reserved execution-slot tags reach these APIs. */
#include "eg_tools.h"
#ifdef EG_BUILD_HAS_STORAGE
#include "eg_fs.h"
#endif

typedef struct {
    const eg_resources_t *resources;
#ifdef EG_BUILD_HAS_POWER
    eg_power_t *power;
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
    eg_connectivity_t *connectivity;
#endif
#ifdef EG_BUILD_HAS_STORAGE
    eg_storage_t *storage;
#endif
} eg_tool_services_t;

static esp_err_t eg_tool_services_admit(void *context, uint8_t owner)
{
    const eg_tool_services_t *s=context;
    if (!s || !s->resources || owner>=EG_RESOURCE_OWNER_LIMIT) return ESP_ERR_INVALID_ARG;
    if (eg_resources_owner_has_claims(s->resources,owner)) return ESP_ERR_INVALID_STATE;
#ifdef EG_BUILD_HAS_STORAGE
    if (eg_fs_owner_has_handles(s->storage,owner)) return ESP_ERR_INVALID_STATE;
#endif
#if defined(EG_BUILD_HAS_CONNECTIVITY) || defined(EG_BUILD_HAS_POWER)
    const uint32_t bit=UINT32_C(1)<<owner;
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
    for (unsigned i=0;i<EG_CONN_KIND_COUNT;++i) {
        eg_conn_status_t state;
        if (eg_conn_status(s->connectivity,i,&state)==ESP_OK && (state.owners&bit))
            return ESP_ERR_INVALID_STATE;
    }
#endif
#ifdef EG_BUILD_HAS_POWER
    eg_power_status_t p;
    if (eg_power_status(s->power,&p)==ESP_OK && ((p.performance_owners|p.no_sleep_owners)&bit))
        return ESP_ERR_INVALID_STATE;
#endif
    return ESP_OK;
}

static esp_err_t eg_tool_services_retire(void *context, uint8_t owner)
{
    const eg_tool_services_t *s=context;
    if (!s || !s->resources || owner>=EG_RESOURCE_OWNER_LIMIT) return ESP_ERR_INVALID_ARG;
    /* Never release raw hardware claims beneath a still-open driver.
     * Private stop must already have confirmed their release. */
    if (eg_resources_owner_has_claims(s->resources,owner)) return ESP_ERR_INVALID_STATE;
#ifdef EG_BUILD_HAS_STORAGE
    if (eg_fs_owner_has_handles(s->storage,owner)) {
        const esp_err_t err=eg_fs_close_owner(s->storage,owner);
        if (err) return err;
        if (eg_fs_owner_has_handles(s->storage,owner)) return ESP_ERR_INVALID_STATE;
    }
#endif
#if defined(EG_BUILD_HAS_CONNECTIVITY) || defined(EG_BUILD_HAS_POWER)
    const uint32_t bit=UINT32_C(1)<<owner;
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
    for (unsigned i=0;i<EG_CONN_KIND_COUNT;++i) {
        eg_conn_status_t state;
        if (eg_conn_status(s->connectivity,i,&state)==ESP_OK && (state.owners&bit)) {
            const esp_err_t err=eg_conn_release(s->connectivity,i,owner);
            if (err) return err;
        }
    }
#endif
#ifdef EG_BUILD_HAS_POWER
    eg_power_status_t p;
    if (eg_power_status(s->power,&p)==ESP_OK && ((p.performance_owners|p.no_sleep_owners)&bit)) {
        const esp_err_t err=eg_power_release(s->power,owner,EG_POWER_REQUIRE_ALL);
        if (err) return err;
    }
#endif
    return eg_tool_services_admit(context,owner);
}

#ifdef EG_BUILD_HAS_POWER
static void eg_tool_services_activity(void *context)
{
    const eg_tool_services_t *s=context;
    if (s && s->power && s->power->running) (void)eg_power_activity(s->power);
}
#endif
