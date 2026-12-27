#include "eg_storage.h"
#include "eg_lifecycle.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
    eg_storage_t *manager;
    eg_capabilities_t *caps;
    uint8_t id;
    unsigned mounts, stops;
    esp_err_t mount_error, stop_error;
    bool held, writable;
} fake_t;

static unsigned sequence[32], sequence_count;

static esp_err_t mount_fake(void *context, bool writable)
{
    fake_t *f = context;
    const eg_volume_status_t *v = eg_storage_status(f->manager, f->id);
    assert(v && v->state == EG_VOLUME_MOUNTING && !v->writable);
    assert(!f->held);
    assert(eg_storage_mount(f->manager, f->id, writable) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_unmount(f->manager, f->id) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_shutdown(f->manager) == ESP_ERR_INVALID_STATE);
    ++f->mounts;
    f->held = true; /* may fail after partial resource acquisition */
    f->writable = writable;
    return f->mount_error;
}

static esp_err_t stop_fake(void *context)
{
    fake_t *f = context;
    const eg_volume_status_t *v = eg_storage_status(f->manager, f->id);
    assert(v && v->state == EG_VOLUME_UNMOUNTING && !v->writable);
    assert(f->held);
    assert(eg_storage_mount(f->manager, f->id, false) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_unmount(f->manager, f->id) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_shutdown(f->manager) == ESP_ERR_INVALID_STATE);
    assert((f->caps->ready & EG_CAP_STORAGE) == (f->manager->mounted ? EG_CAP_STORAGE : 0));
    ++f->stops;
    assert(sequence_count < sizeof(sequence) / sizeof(sequence[0]));
    sequence[sequence_count++] = f->id;
    if (f->stop_error == ESP_OK) f->held = false;
    return f->stop_error;
}
static const eg_storage_ops_t ops = {mount_fake, stop_fake};

static void init_caps(eg_capabilities_t *caps)
{
    assert(eg_capabilities_init(caps, 0, 0, EG_CAP_STORAGE | EG_CAP_DIAGNOSTICS));
    assert(eg_capabilities_set_ready(caps, EG_CAP_DIAGNOSTICS, true));
}

static void descriptor_validation(void)
{
    eg_storage_t s = {0};
    eg_capabilities_t caps;
    init_caps(&caps);
    fake_t f = {.manager=&s, .caps=&caps, .id=3};
    eg_storage_provider_t p[2] = {
        {.id=3, .kind=EG_STORAGE_FLASH, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&f},
        {.id=3, .kind=EG_STORAGE_SDSPI, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&f}
    };
    assert(eg_storage_init(NULL, p, 1, &caps) == ESP_ERR_INVALID_ARG);
    assert(eg_storage_init(&s, NULL, 1, &caps) == ESP_ERR_INVALID_ARG);
    assert(eg_storage_init(&s, p, 3, &caps) == ESP_ERR_INVALID_ARG);
    assert(eg_storage_init(&s, p, 2, &caps) == ESP_ERR_INVALID_ARG);
    p[0].kind = 0;
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_ARG);
    p[0].kind = EG_STORAGE_FLASH;
    p[0].id = EG_STORAGE_NO_VOLUME;
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_ARG);
    p[0].id = 3;
    p[0].capabilities = EG_STORAGE_WRITE;
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_ARG);
    p[0].capabilities = EG_STORAGE_READ | 128;
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_ARG);
    p[0].capabilities = EG_STORAGE_READ;
    const eg_storage_ops_t missing = {.mount=mount_fake};
    p[0].ops = &missing;
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_ARG);
    p[0].ops = &ops;
    assert(eg_capabilities_init(&caps, 0, 0, 0));
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_STATE);
    init_caps(&caps);
    assert(eg_capabilities_set_ready(&caps, EG_CAP_STORAGE, true));
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_STATE);
    init_caps(&caps);
    assert(!f.mounts && !f.stops && !s.initialized);
    assert(eg_storage_init(&s, NULL, 0, &caps) == ESP_OK);
    assert(!eg_storage_status(&s, 3));
    assert(eg_storage_mount(&s, 3, false) == ESP_ERR_NOT_FOUND);
    assert(eg_storage_unmount(&s, 3) == ESP_ERR_NOT_FOUND);
    assert(eg_storage_init(&s, p, 1, &caps) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_shutdown(&s) == ESP_OK && eg_storage_shutdown(&s) == ESP_OK);
    assert(eg_storage_mount(&s, 3, false) == ESP_ERR_INVALID_STATE);
    assert(caps.ready == EG_CAP_DIAGNOSTICS);
}

static void mount_lifecycle(void)
{
    eg_storage_t s = {0};
    eg_capabilities_t caps;
    init_caps(&caps);
    fake_t f = {.manager=&s, .caps=&caps, .id=1};
    fake_t g = {.manager=&s, .caps=&caps, .id=7};
    const eg_storage_provider_t p[] = {
        {.id=1, .kind=EG_STORAGE_FLASH, .capabilities=EG_STORAGE_READ | EG_STORAGE_WRITE,
         .ops=&ops, .context=&f},
        {.id=7, .kind=EG_STORAGE_SDMMC, .capabilities=EG_STORAGE_READ | EG_STORAGE_REMOVABLE,
         .ops=&ops, .context=&g}
    };
    assert(eg_storage_init(&s, p, 2, &caps) == ESP_OK);
    assert(eg_storage_status(&s, 1)->state == EG_VOLUME_UNMOUNTED);
    assert(!f.mounts && !g.mounts && !(caps.ready & EG_CAP_STORAGE));
    assert(eg_storage_mount(&s, 7, true) == ESP_ERR_NOT_SUPPORTED);
    assert(!g.mounts);
    assert(eg_storage_unmount(&s, 7) == ESP_OK && !g.stops);
    assert(eg_storage_mount(&s, 7, false) == ESP_OK && !g.writable);
    assert(eg_storage_mount(&s, 7, false) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_mount(&s, 1, true) == ESP_OK && f.writable);
    assert(eg_storage_status(&s, 1)->writable && !eg_storage_status(&s, 7)->writable);
    assert(s.mounted == 2 && (caps.ready & EG_CAP_STORAGE));
    assert(eg_storage_unmount(&s, 7) == ESP_OK && (caps.ready & EG_CAP_STORAGE));
    assert(eg_storage_mount(&s, 7, false) == ESP_OK);
    sequence_count = 0;
    assert(eg_storage_shutdown(&s) == ESP_OK);
    assert(sequence_count == 2 && sequence[0] == 7 && sequence[1] == 1);
    assert(caps.ready == EG_CAP_DIAGNOSTICS && !s.mounted && !f.held && !g.held);
    assert(eg_storage_status(&s, 1)->state == EG_VOLUME_UNMOUNTED);
    assert(eg_storage_shutdown(&s) == ESP_OK && sequence_count == 2);
}

static void failures(void)
{
    eg_storage_t s = {0};
    eg_capabilities_t caps;
    init_caps(&caps);
    fake_t f = {.manager=&s, .caps=&caps, .id=1, .mount_error=ESP_FAIL};
    fake_t g = {.manager=&s, .caps=&caps, .id=2};
    const eg_storage_provider_t p[] = {
        {.id=1, .kind=EG_STORAGE_SDSPI, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&f},
        {.id=2, .kind=EG_STORAGE_FLASH, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&g}
    };
    assert(eg_storage_init(&s, p, 2, &caps) == ESP_OK);
    assert(eg_storage_mount(&s, 1, false) == ESP_FAIL);
    const eg_volume_status_t *v = eg_storage_status(&s, 1);
    assert(v->state == EG_VOLUME_UNMOUNTED && v->error == ESP_FAIL && v->cleanup_error == ESP_OK);
    assert(f.mounts == 1 && f.stops == 1 && !f.held && !(caps.ready & EG_CAP_STORAGE));
    /* Explicit retry is safe only after confirmed unwind. */
    f.mount_error = ESP_OK;
    assert(eg_storage_mount(&s, 1, false) == ESP_OK);
    assert(eg_storage_unmount(&s, 1) == ESP_OK);
    f.mount_error = ESP_FAIL;
    f.stop_error = ESP_ERR_INVALID_STATE;
    assert(eg_storage_mount(&s, 2, false) == ESP_OK);
    assert(eg_storage_mount(&s, 1, false) == ESP_FAIL);
    assert(v->state == EG_VOLUME_QUARANTINED && v->error == ESP_FAIL &&
           v->cleanup_error == ESP_ERR_INVALID_STATE && f.held);
    assert(eg_storage_mount(&s, 1, false) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_unmount(&s, 1) == ESP_ERR_INVALID_STATE && f.stops == 3);
    assert(caps.ready & EG_CAP_STORAGE);
    g.stop_error = ESP_FAIL;
    assert(eg_storage_shutdown(&s) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_status(&s, 2)->state == EG_VOLUME_QUARANTINED && g.held);
    assert(caps.ready == EG_CAP_DIAGNOSTICS);
    assert(eg_storage_shutdown(&s) == ESP_ERR_INVALID_STATE && g.stops == 1 && f.stops == 3);
}

static void independent_shutdown(void)
{
    eg_storage_t s = {0};
    eg_capabilities_t caps;
    init_caps(&caps);
    fake_t f = {.manager=&s, .caps=&caps, .id=1};
    fake_t g = {.manager=&s, .caps=&caps, .id=2, .stop_error=ESP_FAIL};
    const eg_storage_provider_t p[] = {
        {.id=1, .kind=EG_STORAGE_FLASH, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&f},
        {.id=2, .kind=EG_STORAGE_SDMMC, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&g}
    };
    assert(eg_storage_init(&s, p, 2, &caps) == ESP_OK);
    assert(eg_storage_mount(&s, 1, false) == ESP_OK);
    assert(eg_storage_mount(&s, 2, false) == ESP_OK);
    sequence_count = 0;
    assert(eg_storage_shutdown(&s) == ESP_FAIL);
    assert(sequence_count == 2 && sequence[0] == 2 && sequence[1] == 1);
    assert(!f.held && g.held && !(caps.ready & EG_CAP_STORAGE));
    assert(eg_storage_shutdown(&s) == ESP_FAIL && sequence_count == 2);
}

static eg_storage_t service;
static eg_capabilities_t service_caps;
static fake_t provider = {.manager=&service, .caps=&service_caps, .id=1, .stop_error=ESP_FAIL};
static const eg_storage_provider_t desc = {
    .id=1, .kind=EG_STORAGE_FLASH, .capabilities=EG_STORAGE_READ, .ops=&ops, .context=&provider
};
static int32_t start_service(void)
{
    return eg_storage_init(&service, &desc, 1, &service_caps);
}
static int32_t stop_service(void) { return eg_storage_shutdown(&service); }

static void manager_integration(void)
{
    eg_lifecycle_t lifecycle;
    const eg_manager_t managers[] = {
        {.id=0, .name="capabilities", .flags=EG_MANAGER_REQUIRED},
        {.id=1, .name="storage", .flags=EG_MANAGER_BOOT,
         .dependencies=EG_MANAGER_BIT(0), .init=start_service, .stop=stop_service},
    };
    init_caps(&service_caps);
    assert(eg_lifecycle_init(&lifecycle, managers, 2, NULL));
    assert(eg_lifecycle_boot(&lifecycle, true) == EG_BOOT_SAFE);
    assert(!service.initialized && lifecycle.states[1] == EG_MANAGER_IDLE);
    eg_lifecycle_t normal;
    assert(eg_lifecycle_init(&normal, managers, 2, NULL));
    assert(eg_lifecycle_boot(&normal, false) == EG_BOOT_NORMAL);
    assert(service.initialized && normal.states[1] == EG_MANAGER_ACTIVE);
    assert(!provider.mounts && !(service_caps.ready & EG_CAP_STORAGE));
    assert(eg_storage_mount(&service, 1, false) == ESP_OK);
    assert(!eg_lifecycle_shutdown(&normal));
    assert(normal.states[1] == EG_MANAGER_CLEANUP_FAILED);
    assert(normal.states[0] == EG_MANAGER_RETAINED);
    assert(provider.stops == 1 && !(service_caps.ready & EG_CAP_STORAGE));
    assert(!eg_lifecycle_shutdown(&normal) && provider.stops == 1);
}

int main(void)
{
    assert(sizeof(eg_capabilities_t) == 16);
    descriptor_validation();
    mount_lifecycle();
    failures();
    independent_shutdown();
    manager_integration();
    printf("Storage lifecycle, ownership boundary and quarantine tests passed; host registry %zu bytes\n",
           sizeof(eg_storage_t));
    return 0;
}
