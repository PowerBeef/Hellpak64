// Host stand-in for the clock and the cartridge port.
#pragma once
#include <stdint.h>
#define TICKS_PER_SECOND 46875000
extern uint32_t now;
#define TICKS_READ() now
#define TICKS_SINCE(t) ((int32_t)(now-(t)))
void io_write(uint32_t address, uint32_t data);
uint32_t io_read(uint32_t address);
