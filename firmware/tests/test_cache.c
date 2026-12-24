/* Exercise the production label cache, including simulated PSRAM loss. */
#include "ui_fixtures.h"
#include "../project/ap/ui.c"

int main(void)
{
    #include "ink_pairs.inc"
    for(unsigned j=0;j<COUNT(ink_pairs);j++){
        unsigned a=ink_pairs[j][0],b=ink_pairs[j][1],cp=ink_pairs[j][2];
        assert(ink_combine(a,b)==cp && index_for(cp)!='?'-32);
        uint8_t input[8]={0};
        unsigned start=ink_emit_bmp(input,cp);
        assert(ink_scalar(input)==cp && start>=2 && start<=3);
    }
    assert(COUNT(ink_pairs)==347 && !ink_combine(0x624b,0x30c));
    puts("PASS all 347 canonical two-codepoint combinations including Pinyin tones");
    unsigned aliases=0;
    for(unsigned c=0;c<0x2fa20;c++){
        unsigned e=ink_equivalent(c);
        if(!e)continue;
        ++aliases;assert(index_for(c)==index_for(e) && index_for(c)!='?'-32u);
    }
    assert(aliases==1095 && index_for(0x2f1c)==index_for(0x53c8));
    assert(index_for(0x2f800)==index_for(0x4e3d));
    puts("PASS 1095 CJK compatibility / Kangxi glyph fallbacks without replacing native glyphs");
    assert(tile_pool() && sizeof(tile_pool_t)==38400u);
    static const unsigned sizes[]={20,22,24,28,32};
    for(unsigned i=0;i<COUNT(sizes);i++){
        unsigned size=sizes[i],len=size*((size+7)/8);
        unsigned count=size==24?INK_GLYPH_COUNT:COUNT(label_chars);
        for(unsigned n=3;n<count;n+=size==24?47u:5u){
            unsigned char copy[128];
            uint8_t *p=(uint8_t*)face_tile(n,size);
            memcpy(copy,p,len);
            assert(face_tile(n,size)==p);
            p[(n*29u)%len]^=128;
            assert(memcmp(copy,p,len));
            assert(!memcmp(copy,face_tile(n,size),len));
        }
    }
    /* Alternate UI/body and small/title buckets with identical indices.
     * A cache hit must return the correct strike even after a size change. */
    for(unsigned i=0;i<COUNT(label_chars);i++){
        uint8_t ref[128];
#define CHECK_LABEL(w,idx) do{ \
    ink_decode(ref,w,zone##w,label##w+offset##w[i],label##w+offset##w[i+1]); \
    assert(!memcmp(ref,face_tile(idx,w),(w)*(((w)+7)/8))); \
}while(0)
        CHECK_LABEL(20,i);CHECK_LABEL(22,i);CHECK_LABEL(20,i);
        CHECK_LABEL(28,i);CHECK_LABEL(32,i);CHECK_LABEL(28,i);
        CHECK_LABEL(24,INK_GLYPH_COUNT+i);
        unsigned n=index_for(label_chars[i]);ink_unpack_glyph(ref,n);
        assert(!memcmp(ref,face_tile(n,24),72));
        CHECK_LABEL(24,INK_GLYPH_COUNT+i);
#undef CHECK_LABEL
    }
    for(unsigned i=0;i<COUNT(prose_chars);i++){
        uint8_t ref[128];
        ink_decode(ref,32,zone32,prose32+prose_index[i],prose32+prose_index[i+1]);
        assert(!memcmp(ref,large_prose(prose_chars[i],32),128));
        (void)face_tile(i%COUNT(label_chars),28);
        uint8_t wide[180];
        ink_decode36(wide,zone36,prose36+prose36_index[i],prose36+prose36_index[i+1]);
        uint8_t *hit=(uint8_t *)large_prose(prose_chars[i],36);
        assert(!memcmp(wide,hit,180));
        hit[179]^=1;
        assert(!memcmp(wide,large_prose(prose_chars[i],36),180));
        assert(!memcmp(ref,large_prose(prose_chars[i],32),128));
    }
    assert(!large_prose(0x20000,32) && !large_prose(0x20000,36));
    for(unsigned i=0;i<COUNT(title_keys);i++)
        assert(headline(title_keys[i]&65535,title_keys[i]>>16)==title_bits+title_offset[i]);
    for(unsigned i=0;i<COUNT(symbol_map);i++){
        unsigned cp=symbol_map[i]>>8,idx=symbol_map[i]&255;
        assert(idx<COUNT(symbols) && pictogram(cp)==symbols[idx]);
        if(i)assert((symbol_map[i-1]>>8)<cp);
    }
    for(unsigned i=0;i<COUNT(symbols);i++){
        const uint8_t *d=symbols[i];
        unsigned ink_count=0;
        for(unsigned j=0;j<72;j++){
            if(j%3==0)assert(!(d[j]&128));
            if(j%3==2)assert(!(d[j]&1));
            if(j<3 || j>=69)assert(!d[j]);
            ink_count+=(unsigned)__builtin_popcount(d[j]);
        }
        assert(ink_count>28 && ink_count<360);
    }
    assert(pictogram(0x1f321) && !pictogram(0x20000));
    printf("PASS %u monochrome pictograms, %u Unicode symbols, 1px gutter\n",
           (unsigned)COUNT(symbols),(unsigned)COUNT(symbol_map));
    puts("PASS 38,400-byte glyph pool, all 6 sizes, alternating body and UI, CRC recovery from injected tile corruption");
}
