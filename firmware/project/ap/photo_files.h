#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "reader/document.h"

/* D4 writes cannot address these read-only originals. The only filenames
 * used by the board come from the current card's PHOTOS directory. */
enum { PHOTO_LOCAL=100, PHOTO_ORIGINAL_MAX=2*1024*1024, PHOTO_JPEG_MAX=8*1024*1024 };
typedef struct {
    uint8_t *pixels;
    unsigned w,h;
} photo_light_t;
unsigned originals_scan(uint8_t *ids,unsigned capacity);
const char *original_name(unsigned id);
bool original_load(unsigned id,photo_light_t *out);
bool original_read(const doc_source_t *src,photo_light_t *out);
bool original_decode(const uint8_t *p,unsigned n,photo_light_t *out);
void original_release(photo_light_t *out);
