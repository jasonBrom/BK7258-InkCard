#pragma once
#include "board_io.h"
/* Short, synchronous read groups for the UI owner. Writes are rejected
 * inside a group. The outermost end always drops both mount and power. */
void storage_read_begin(void);
void storage_read_end(void);
bool storage_ready(void);
int storage_size(const char *file);
/* Read at most cap bytes. Return the whole file size, or <0 on failure. */
int storage_head(const char *file,void *dst,unsigned cap);
bool storage_read(const char *file, void *dst, unsigned len);
bool storage_write(const char *file, const void *src, unsigned len);
uint8_t storage_install_model(const uint8_t *src,unsigned size,uint32_t id,uint32_t epoch);
bool storage_add(const char *file, const void *src, unsigned len);
bool photo_load(const char *file, uint8_t *frame);
unsigned photo_index(uint8_t *ids, unsigned cap);
