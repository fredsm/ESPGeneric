#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Shared by the owner task and HTTPS worker. Never call from an ISR. */
enum { EG_PRESSURE_LOW=1, EG_PRESSURE_FRAGMENTED=2, EG_PRESSURE_INVALID=4,
       EG_PRESSURE_CLOCK=8, EG_PRESSURE_ALLOC=16 };
enum { EG_REFUSE_TOOLS=1, EG_REFUSE_MEMBER, EG_REFUSE_FILES, EG_REFUSE_STORAGE,
       EG_REFUSE_INTERFACE, EG_REFUSE_HTTPS, EG_REFUSE_AUTOMATION, EG_REFUSE_CACHE,
       EG_REFUSE_CLEANUP, EG_REFUSE_POWER, EG_REFUSE_SCANOUT, EG_REFUSE_MEMORY };
enum { EG_PRESSURE_WORDS=16, EG_PRESSURE_PAGES=4 };
bool eg_work_pressure(void);
bool eg_work_saving(void);
void eg_work_power(bool saving, uint32_t performance, uint32_t awake);
void eg_work_refused(unsigned reason);
void eg_work_lane(unsigned owner, bool acquired);
void eg_work_cache(int bytes, bool reclaimed);
void eg_work_memory(bool external, uint32_t current, uint32_t owners);
bool eg_work_page(unsigned page, uint32_t words[EG_PRESSURE_WORDS]);
