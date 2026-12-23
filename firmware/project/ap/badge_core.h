#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

enum { BADGE_W=480, BADGE_H=800, BADGE_FB_SIZE=48000 };
bool badge_due(uint32_t now, uint32_t deadline);
uint32_t badge_crc_extend(uint32_t prior,const void *data,size_t n);
uint32_t badge_crc32(const void *p, size_t n);
uint16_t badge_battery_mv(uint16_t adc_pin_mv);
void badge_pixel(uint8_t *fb,int x,int y,bool black);
void badge_text(uint8_t *fb,int x,int y,const char *text,unsigned scale);
void badge_rect(uint8_t *fb,int x,int y,int w,int h,bool black);
