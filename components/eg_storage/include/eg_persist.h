#pragma once
#include "eg_fs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Small caller-serialized binary records. No heap, native backend access,
 * automatic mount, migration or retry. Format: 16-byte little-endian header
 * (EGP1, nonzero uint32 schema, uint32 payload size, CRC-32 of first 12 bytes
 * and payload), then exactly size bytes. Record integrity is not security. */
#define EG_PERSIST_MAX EG_FS_IO_MAX

/* Load requires the exact expected schema and payload length (1..4096).
 * After valid arguments, any failure clears the output, including failed
 * close. Caller buffer must not alias storage state or path. */
esp_err_t eg_persist_load(eg_storage_t *, uint8_t owner, uint8_t volume,
                          const char *path, uint32_t schema, void *payload, size_t size);

/* replace=false exclusively creates a NEW file. replace=true explicitly
 * creates/truncates the destination: it is destructive and NOT atomic or
 * crash safe. Do not use for irreplaceable data without a separate recovery
 * policy. An interrupted or failed write can leave a partial file; never
 * silently delete or repair it. Success includes native close/flush.
 * Both helpers return the operation error before a close error; uncertain
 * cleanup is recorded by the storage manager and quarantines the volume. */
esp_err_t eg_persist_save(eg_storage_t *, uint8_t owner, uint8_t volume,
                          const char *path, uint32_t schema, const void *payload,
                          size_t size, bool replace);

#ifdef __cplusplus
}
#endif
