#pragma once
#include "eg_fs.h"
#include "eg_memory.h"
#include "eg_managers.h"

enum { IX_OWNER=254, IX_PAGE=4, IX_HISTORY=6 };
typedef struct { uint32_t version, boots, crashes, reason[4]; } eg_boot_log_t;
typedef struct {
    eg_storage_t *fs;
    eg_storage_watch_t watch;
    eg_event_bus_t *events;
    eg_event_t recent[IX_HISTORY];
    unsigned event_count,source_revision;
    bool missing,orphan;
    eg_boot_log_t log;
    bool persistent;
    unsigned reset,stack,installed,enabled,faults;
    uint32_t tracked[2],owners[2],reason,recoveries,refusals;
    bool monitored;
    const char *build;
    esp_err_t (*save)(eg_boot_log_t *);
    void (*sample)(void);
    uint32_t transfer_min,transfer_max,percent;
    size_t (*grant)(bool low);
    unsigned exchange,slot;
    eg_memory_info_t heap,base;
    uint64_t sampled;
    unsigned drops,queued,history[IX_HISTORY],samples,peak,pressure;
    bool paused;
    unsigned volume,source_volume,stage,offset,count,filter,editor;
    bool more,sort,move,pending,hex,known;
    uint32_t generation,source_generation,revision;
    uint64_t total,available,quota,position,length;
    char dir[256],path[256],from[256],temp[256],edit[48],name[48];
    eg_fs_dirent_t page[IX_PAGE];
    eg_fs_info_t selected;
    eg_fs_handle_t input,output;
    uint8_t data[512],verify[512];
    char preview[128],report[224];
    const char *result;
} eg_inspector_t;
esp_err_t eg_inspector_exchange(eg_inspector_t *,bool,void *,size_t);
void eg_inspector_event(const eg_event_t *,void *);
void eg_inspector_stop(eg_inspector_t *);
