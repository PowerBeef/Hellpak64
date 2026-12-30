#ifndef FAKE_DFS
#define FAKE_DFS
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#ifndef PI_ADDR
#define PI_ADDR
typedef uint32_t pi_addr_t;
#endif
int dfs_open(const char*);int dfs_close(int);int dfs_size(int);int dfs_read(void*,int,int,int);int dfs_seek(int,int,int);uint32_t dfs_rom_addr(const char*);
#endif
