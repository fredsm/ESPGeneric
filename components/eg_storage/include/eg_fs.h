#pragma once
#include "eg_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bounds count bytes, not Unicode codepoints. Paths are volume-relative,
 * slash-separated and already canonical. Empty path denotes root only for
 * stat and directory open. No slash prefix/suffix, traversal or drive prefix. */
#define EG_FS_PATH_MAX 255
#define EG_FS_NAME_MAX 255
#define EG_FS_IO_MAX 4096

/* Canonical path validation shared with trusted native providers. */
bool eg_fs_path_valid(const char *path, bool root);
typedef uint32_t eg_fs_handle_t;
#define EG_FS_INVALID_HANDLE UINT32_C(0)

enum {
    EG_FS_OPEN_READ = 1u, EG_FS_OPEN_WRITE = 2u, EG_FS_OPEN_CREATE = 4u,
    EG_FS_OPEN_TRUNCATE = 8u, EG_FS_OPEN_APPEND = 16u, EG_FS_OPEN_EXCLUSIVE = 32u
};
typedef enum { EG_FS_SEEK_SET, EG_FS_SEEK_CUR, EG_FS_SEEK_END } eg_fs_whence_t;
typedef enum { EG_FS_FILE = 1, EG_FS_DIRECTORY } eg_fs_kind_t;

typedef struct {
    uint64_t size;
    uint8_t kind;
} eg_fs_info_t;

/* One caller-owned entry, never retained by the service. Provider skips
 * dot entries; names must be a single canonical path component. */
typedef struct {
    eg_fs_info_t info;
    char name[EG_FS_NAME_MAX + 1];
} eg_fs_dirent_t;

/* Provider contract: all calls synchronous, same owner task, no callback
 * re-entry. Only the selected volume namespace is accessible (no aliases
 * or symlinks escaping it). No native handles or caller buffers are retained
 * after an operation, except provider-owned open objects represented by
 * native tokens. Native 0 is invalid (encode integer descriptors if needed).
 * On open failure, set native nonzero if anything needs closing; zero must
 * confirm no acquired object. Success requires nonzero native. Close success
 * confirms complete release (including native flush); unknown cleanup
 * quarantines the entire volume. No automatic retry. A read/write result
 * may return partial bytes even on error, never above requested length.
 * Directory next returns ESP_OK with end=true on exhaustion, no truncation.
 * Mutation callbacks must enforce access policy; remove is nonrecursive.
 * Rename stays on one volume and must not silently replace its destination.
 * Seek must reject unsupported offsets rather than truncate them. */
typedef struct eg_fs_ops {
    esp_err_t (*file_open)(void *, const char *, uint8_t mode, uintptr_t *);
    esp_err_t (*file_close)(void *, uintptr_t);
    esp_err_t (*read)(void *, uintptr_t, void *, size_t, size_t *);
    esp_err_t (*write)(void *, uintptr_t, const void *, size_t, size_t *);
    esp_err_t (*seek)(void *, uintptr_t, int64_t, eg_fs_whence_t, uint64_t *);
    esp_err_t (*dir_open)(void *, const char *, uintptr_t *);
    esp_err_t (*dir_close)(void *, uintptr_t);
    esp_err_t (*dir_next)(void *, uintptr_t, eg_fs_dirent_t *, bool *);
    esp_err_t (*stat)(void *, const char *, eg_fs_info_t *);
    esp_err_t (*mkdir)(void *, const char *);
    esp_err_t (*remove)(void *, const char *);
    esp_err_t (*rename)(void *, const char *, const char *);
#ifdef EG_INSPECTOR
    esp_err_t (*space)(void *, uint64_t *total, uint64_t *available, uint64_t *writable);
#endif
} eg_fs_ops_t;

/* Four combined file/directory slots. Tokens are not reused within the
 * one-shot storage instance; exhaustion of the token counter fails closed.
 * Every handle operation requires the opening owner's ID (0..254), a
 * mounted volume and a valid handle/type/mode. IDs are trusted caller labels,
 * not task identity or a security boundary. No per-owner capacity reservation.
 * Missing filesystem provider returns ESP_ERR_NOT_SUPPORTED. A full handle
 * table returns ESP_ERR_NO_MEM. Read/write accept at most EG_FS_IO_MAX bytes;
 * zero-sized transfers do not call the provider. Directory EOF is explicit. */
esp_err_t eg_fs_open(eg_storage_t *, uint8_t owner, uint8_t volume, const char *path, uint8_t mode,
                     eg_fs_handle_t *handle);
esp_err_t eg_fs_close(eg_storage_t *, uint8_t owner, eg_fs_handle_t handle);
/* Read-only owner query includes retained handles. */
bool eg_fs_owner_has_handles(const eg_storage_t *, uint8_t owner);
/* Retiring owner: close its handles newest-first across mounted volumes.
 * Other owners remain untouched unless a close failure quarantines the
 * shared volume. Continue independent volumes; report retained cleanup error. */
esp_err_t eg_fs_close_owner(eg_storage_t *, uint8_t owner);
esp_err_t eg_fs_read(eg_storage_t *, uint8_t owner, eg_fs_handle_t, void *, size_t, size_t *received);
esp_err_t eg_fs_write(eg_storage_t *, uint8_t owner, eg_fs_handle_t, const void *, size_t, size_t *written);
esp_err_t eg_fs_seek(eg_storage_t *, uint8_t owner, eg_fs_handle_t, int64_t, eg_fs_whence_t, uint64_t *position);
esp_err_t eg_fs_dir_open(eg_storage_t *, uint8_t owner, uint8_t volume, const char *, eg_fs_handle_t *);
esp_err_t eg_fs_dir_next(eg_storage_t *, uint8_t owner, eg_fs_handle_t, eg_fs_dirent_t *, bool *end);
esp_err_t eg_fs_stat(eg_storage_t *, uint8_t volume, const char *, eg_fs_info_t *);
esp_err_t eg_fs_mkdir(eg_storage_t *, uint8_t volume, const char *);
esp_err_t eg_fs_remove(eg_storage_t *, uint8_t volume, const char *);
esp_err_t eg_fs_rename(eg_storage_t *, uint8_t volume, const char *from, const char *to);

#ifdef __cplusplus
}
#endif
