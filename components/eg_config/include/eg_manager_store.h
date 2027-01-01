#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
int32_t eg_manager_store(unsigned key,bool write,void *data,size_t bytes);
