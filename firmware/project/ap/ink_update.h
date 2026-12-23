#pragma once
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
/* SDK's non-A/B RBL: 96 byte header followed by compressed AP+CP. */
enum { UP_START=0x462000u, UP_CAP=3400u*1024u, UP_HEAD=96, UP_STEP=4096,
       UP_VERSION=0x04000du };
static inline uint32_t up_le(const uint8_t *d)
{
    return (uint32_t)d[0]|(uint32_t)d[1]<<8|(uint32_t)d[2]<<16|(uint32_t)d[3]<<24;
}
static inline bool up_rbl(const uint8_t *d, unsigned n)
{
    if(n<=UP_HEAD || n>UP_CAP || memcmp(d,"RBL\0",4) ||
       d[4]!=2 || d[5]!=1 || memcmp(d+12,"app\0",4))return false;
    unsigned unpack=up_le(d+84);
    return unpack>1280u*1024u && unpack<=4160u*1024u &&
        up_le(d+88)==n-UP_HEAD && up_le(d+92)==badge_crc32(d,92) &&
        up_le(d+76)==badge_crc32(d+UP_HEAD,n-UP_HEAD);
}
static inline bool up_manifest(const uint8_t *d,unsigned n,unsigned v,bool apply)
{
    return !memcmp(d+12,"INK-BK7258-462000-RBL1",22) &&
        n>UP_HEAD && n<=UP_CAP && (v>>16)==(UP_VERSION>>16) && (!apply || v>UP_VERSION);
}
