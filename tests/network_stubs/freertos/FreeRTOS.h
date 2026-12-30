#pragma once
#include <stdint.h>
#include <assert.h>
typedef uint32_t TickType_t;
typedef struct { unsigned held; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED {0}
#define pdTRUE 1
#define taskENTER_CRITICAL(p) do { assert(!(p)->held); (p)->held=1; } while(0)
#define taskEXIT_CRITICAL(p) do { assert((p)->held); (p)->held=0; } while(0)

#ifndef pdMS_TO_TICKS
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#endif
