/* Compare all decompressed cells against the ordered aggregate of
 * the original MiSans rasters. The host also checks the full SHA-256. */
#include <stdint.h>
#include <stdio.h>
#include "badge_core.h"
#include "ink_assets.inc"
#include "ink_unpack.h"
int main(void)
{
    uint8_t bits[72];
    uint32_t digest=0;
    for(unsigned i=0;i<INK_GLYPH_COUNT;i++){
        ink_unpack_glyph(bits,i);
        digest=digest*1664525u ^ badge_crc32(bits,sizeof bits);
    }
    if(INK_GLYPH_COUNT!=29549 || digest!=UINT32_C(0x5344eabc))return 1;
    printf("PASS Cortex-M33 %u glyphs, ordered CRC aggregate %08lX\n",INK_GLYPH_COUNT,(unsigned long)digest);
    return 0;
}
