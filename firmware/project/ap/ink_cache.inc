/* Only the render task owns this pool. Font data stays in Flash. A
 * PSRAM miss costs a single glyph decode and never prevents drawing.
 * Cache keys are in SRAM. Validate the data on reuse after sleep. */
#ifndef BOOK_HOST_TEST
#include <os/mem.h>
#endif
#include "mi_labels.inc"
#include "mi_reading.inc"
/* UI and body strikes share a pool. Keep keys disjoint, including
 * both sizes of the same character used on a style-preview screen. */
enum { PROSE_BASE=2*sizeof label_chars/sizeof *label_chars,
       PROSE36_BASE=PROSE_BASE+sizeof prose_chars/sizeof *prose_chars };
_Static_assert(PROSE36_BASE+sizeof prose_chars/sizeof *prose_chars < 65536, "tile key range");

enum { GLYPH_WAYS=8, BODY_SETS=32, COMPACT_SETS=16, TITLE_SETS=8 };
typedef struct {
    uint8_t body[BODY_SETS][GLYPH_WAYS][72];
    uint8_t small[COMPACT_SETS][GLYPH_WAYS][66];
    uint8_t large[TITLE_SETS][GLYPH_WAYS][180];
} tile_pool_t;
typedef struct {
    uint16_t id[GLYPH_WAYS];
    uint32_t crc[GLYPH_WAYS];
    uint8_t next;
} tile_set_t;
static tile_set_t sets[BODY_SETS+COMPACT_SETS+TITLE_SETS];
static tile_pool_t *tile_pool(void)
{
#if defined(INK_NO_CACHE)
    return NULL;
#elif defined(BOOK_HOST_TEST)
    static tile_pool_t pool;
    return &pool;
#else
    static tile_pool_t *pool;
    static bool tried;
    if(!tried){
        tried=true;
        pool=psram_malloc(sizeof *pool);
    }
    return pool;
#endif
}
static const uint8_t *face_tile(unsigned idx,unsigned size)
{
    static uint8_t scratch[180];
    tile_pool_t *pool=tile_pool();
    /* Each set may share storage with one other size. The full 24px
     * catalogue is followed by UI-only 24px alternate glyphs. */
    unsigned key=idx+1u+(size==22 || size==28 ? sizeof label_chars/sizeof *label_chars : 0u);
    unsigned hash=idx^(idx>>5)^(idx>>10);
    uint8_t *p=scratch;
    tile_set_t *set=NULL;
    unsigned way=0,bytes=0;
    uint8_t (*body)[72]=NULL,(*small)[66]=NULL,(*large)[180]=NULL;
    if(pool){
        if(size==24){
            unsigned group=hash&(BODY_SETS-1);
            set=sets+group;body=pool->body[group];bytes=72;
        }else if(size<=22){
            unsigned group=hash&(COMPACT_SETS-1);
            set=sets+BODY_SETS+group;small=pool->small[group];bytes=size*3;
        }else{
            unsigned group=hash&(TITLE_SETS-1);
            set=sets+BODY_SETS+COMPACT_SETS+group;large=pool->large[group];bytes=size==36?180:128;
        }
        for(way=0;way<GLYPH_WAYS;way++)if(set->id[way]==key)break;
        bool found=way<GLYPH_WAYS;
        if(!found)way=set->next++&(GLYPH_WAYS-1);
        p=body?body[way]:small?small[way]:large[way];
        if(found && set->crc[way]==badge_crc32(p,bytes))return p;
    }
    if(size==24){
        if(idx<INK_GLYPH_COUNT)ink_unpack_glyph(p,idx);
        else {
            unsigned i=idx-INK_GLYPH_COUNT;
            ink_decode(p,24,zone24,label24+offset24[i],label24+offset24[i+1]);
        }
    }
    else if(size==22)ink_decode(p,22,zone22,label22+offset22[idx],label22+offset22[idx+1]);
    else if(size==28)ink_decode(p,28,zone28,label28+offset28[idx],label28+offset28[idx+1]);
    else if(size==20)ink_decode(p,20,zone20,label20+offset20[idx],label20+offset20[idx+1]);
    else if(size==36){
        unsigned i=idx-PROSE36_BASE;
        ink_decode36(p,zone36,prose36+prose36_index[i],prose36+prose36_index[i+1]);
    }
    else if(idx>=PROSE_BASE){
        unsigned i=idx-PROSE_BASE;
        ink_decode(p,32,zone32,prose32+prose_index[i],prose32+prose_index[i+1]);
    }
    else ink_decode(p,32,zone32,label32+offset32[idx],label32+offset32[idx+1]);
    if(set){
        set->id[way]=(uint16_t)key;
        set->crc[way]=badge_crc32(p,bytes);
    }
    return p;
}
