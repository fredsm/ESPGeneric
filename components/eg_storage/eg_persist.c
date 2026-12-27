#include "eg_persist.h"
#include "eg_storage_private.h"
#include <string.h>

#define HEADER_SIZE 16u
#define MAGIC UINT32_C(0x31504745) /* EGP1 on wire */

static void put32(uint8_t *p, uint32_t n)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (8u*i));
}
static uint32_t get32(const uint8_t *p)
{
    uint32_t n = 0;
    for (unsigned i = 0; i < 4; ++i) n |= (uint32_t)p[i] << (8u*i);
    return n;
}

/* Standard reflected CRC-32 (IEEE), no lookup table or SDK dependency. */
static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n)
{
    while (n--) {
        crc ^= *p++;
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xedb88320) : 0u);
    }
    return crc;
}
static uint32_t record_crc(const uint8_t *header, const void *payload, size_t size)
{
    return ~crc_update(crc_update(UINT32_MAX, header, 12), payload, size);
}

static bool valid(const eg_storage_t *s, uint8_t owner, const char *path,
                  uint32_t schema, const void *p, size_t n)
{
    return s && owner != EG_STORAGE_NO_OWNER && schema && p && n &&
        n <= EG_PERSIST_MAX && eg_fs_path_valid(path, false);
}

/* Short successful I/O is allowed, but zero progress must terminate.
 * Max request is EG_FS_IO_MAX, no extra payload buffer. */
static esp_err_t exact_read(eg_storage_t *s, uint8_t owner, eg_fs_handle_t h,
                            void *data, size_t n)
{
    uint8_t *p = data;
    while (n) {
        size_t done;
        esp_err_t err = eg_fs_read(s, owner, h, p, n, &done);
        if (err) return err;
        if (!done) return ESP_ERR_INVALID_SIZE;
        p += done;
        n -= done;
    }
    return ESP_OK;
}
static esp_err_t exact_write(eg_storage_t *s, uint8_t owner, eg_fs_handle_t h,
                             const void *data, size_t n)
{
    const uint8_t *p = data;
    while (n) {
        size_t done;
        esp_err_t err = eg_fs_write(s, owner, h, p, n, &done);
        if (err) return err;
        if (!done) return ESP_FAIL;
        p += done;
        n -= done;
    }
    return ESP_OK;
}
static esp_err_t finish(eg_storage_t *s, uint8_t owner, eg_fs_handle_t h, esp_err_t err)
{
    esp_err_t close = eg_fs_close_after(s, owner, h, err);
    return err ? err : close;
}

esp_err_t eg_persist_load(eg_storage_t *s, uint8_t owner, uint8_t volume,
                          const char *path, uint32_t schema, void *payload, size_t size)
{
    if (!valid(s, owner, path, schema, payload, size)) return ESP_ERR_INVALID_ARG;
    eg_fs_handle_t h;
    esp_err_t err = eg_fs_open(s, owner, volume, path, EG_FS_OPEN_READ, &h);
    if (!err) {
        uint8_t header[HEADER_SIZE];
        err = exact_read(s, owner, h, header, sizeof(header));
        if (!err && get32(header) != MAGIC) err = ESP_ERR_INVALID_RESPONSE;
        if (!err && get32(header+4) != schema) err = ESP_ERR_INVALID_VERSION;
        if (!err && get32(header+8) != size) err = ESP_ERR_INVALID_SIZE;
        if (!err) err = exact_read(s, owner, h, payload, size);
        if (!err && get32(header+12) != record_crc(header, payload, size))
            err = ESP_ERR_INVALID_CRC;
        if (!err) {
            uint8_t extra;
            size_t n;
            err = eg_fs_read(s, owner, h, &extra, 1, &n);
            if (!err && n) err = ESP_ERR_INVALID_SIZE;
        }
        err = finish(s, owner, h, err);
    }
    if (err) memset(payload, 0, size);
    return err;
}

esp_err_t eg_persist_save(eg_storage_t *s, uint8_t owner, uint8_t volume,
                          const char *path, uint32_t schema, const void *payload,
                          size_t size, bool replace)
{
    if (!valid(s, owner, path, schema, payload, size)) return ESP_ERR_INVALID_ARG;
    uint8_t header[HEADER_SIZE];
    put32(header, MAGIC);
    put32(header+4, schema);
    put32(header+8, (uint32_t)size);
    put32(header+12, record_crc(header, payload, size));
    eg_fs_handle_t h;
    const uint8_t mode = EG_FS_OPEN_WRITE | EG_FS_OPEN_CREATE |
                         (replace ? EG_FS_OPEN_TRUNCATE : EG_FS_OPEN_EXCLUSIVE);
    esp_err_t err = eg_fs_open(s, owner, volume, path, mode, &h);
    if (err) return err;
    err = exact_write(s, owner, h, header, sizeof(header));
    if (!err) err = exact_write(s, owner, h, payload, size);
    return finish(s, owner, h, err);
}
