// Host stand-in for the cartridge save chip used by tests/save/check.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {uint32_t total_size,sector_size,page_size;} flashram_info_t;
bool flashram_init(void *config, flashram_info_t *info);
int flashram_read(void *to, uint32_t offset, int bytes);
