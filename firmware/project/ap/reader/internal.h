#pragma once
#include "document.h"
#include <string.h>
#include <limits.h>
#ifdef BOOK_HOST_TEST
#include <stdlib.h>
#define doc_malloc malloc
#define doc_realloc realloc
#define doc_free free
#else
#include <os/mem.h>
#define doc_malloc psram_malloc
#define doc_realloc psram_realloc
#define doc_free psram_free
#endif

typedef uint8_t byte;
typedef struct { const byte *p; unsigned n; } slice_t;
typedef struct {
    const doc_source_t *src;
    document_t *out;
    doc_window_t *window;
    unsigned capacity;
    doc_result_t error;
    bool pending_space,heading,preview;
    unsigned preview_left,member;
    doc_stop_t *stop;
} builder_t;
static inline unsigned be16(const byte *p){return ((unsigned)p[0]<<8)|p[1];}
static inline uint32_t be32(const byte *p){return ((uint32_t)be16(p)<<16)|be16(p+2);}
static inline unsigned le16(const byte *p){return p[0]|((unsigned)p[1]<<8);}
static inline uint32_t le32(const byte *p){return le16(p)|((uint32_t)le16(p+2)<<16);}
static inline bool fits(unsigned i,unsigned n,unsigned end){return i<=end && n<=end-i;}
static inline bool fail(builder_t *b,doc_result_t error){
    if(!b->error)b->error=error;
    return false;
}
static inline bool space_byte(byte c){return c==' ' || c=='\r' || c=='\n' || c=='\t';}
static inline unsigned fold(byte c){return c>='A' && c<='Z'?c+32u:c;}
static inline bool same(slice_t a,slice_t b){return a.n==b.n && (!a.n || !memcmp(a.p,b.p,a.n));}
static inline bool tag_is(slice_t s,const char *literal){
    for(unsigned i=0;i<s.n;i++)if(!literal[i] || fold(s.p[i])!=(unsigned char)literal[i])return false;
    return literal[s.n]==0;
}

bool fetch(builder_t *b,unsigned offset,void *dst,unsigned n);
byte *allocate(builder_t *b,unsigned n);
bool extend_text(builder_t *b,const void *p,unsigned n);
void paragraph(builder_t *b);
doc_link_t *doc_new_link(builder_t *b);
bool plain(builder_t *b,const byte *data,unsigned n);
bool valid_utf8(const byte *p,unsigned n);
unsigned encode_utf8(byte *dst,uint32_t cp);
void metadata(char *out,unsigned cap,slice_t s);
bool markup(builder_t *b,const byte *data,unsigned n,doc_kind_t mode);
bool read_package(builder_t *b,doc_kind_t mode);
bool read_kindle(builder_t *b);
bool legacy_text(builder_t *b,slice_t source,bool html,unsigned cp);
void doc_thumbnail(builder_t *b,const byte *data,unsigned n);

typedef struct {
    slice_t name,attrs,text;
    bool end,empty,cdata;
} tag_t;
typedef struct { const byte *p; unsigned n,at; bool bad; } xml_t;
bool next_tag(xml_t *xml,tag_t *tag);
slice_t attribute(tag_t tag,const char *name);
bool unescape(slice_t source,char *dst,unsigned capacity);
