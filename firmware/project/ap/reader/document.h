#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Inputs stay read-only, even on malformed ZIPs or incomplete transfers.
 * Addresses are offsets inside a single opened file, never paths from a book. */
enum { DOC_MAX_SOURCE=512*1024*1024, DOC_MAX_TEXT=4*1024*1024 };
enum { DOC_SLICE=192*1024 };
typedef struct {
    unsigned index,count;
    uint32_t identity;
    /* The reader already owns this exact volume's artwork, or is
     * switching a text segment whose optional artwork is discarded. */
    bool skip_cover;
} doc_window_t;
typedef enum { DOC_NONE, DOC_TXT, DOC_MD, DOC_HTML, DOC_FB2, DOC_DOCX,
               DOC_EPUB, DOC_MOBI, DOC_AZW, DOC_AZW3, DOC_PDB } doc_kind_t;
typedef struct {
    void *file;
    uint32_t size;
    bool (*read)(void *file,uint32_t at,void *dst,unsigned bytes);
} doc_source_t;
/* Optional, bounded publisher navigation. Member is a ZIP directory
 * position, never a path. Only the open part has resolved byte offsets. */
enum { DOC_LINK_MAX=384, DOC_LINK_LABEL=64 };
typedef struct {
    uint32_t member,offset;
    uint16_t part;
    char label[DOC_LINK_LABEL],fragment[56];
} doc_link_t;
typedef struct {
    uint8_t *text;                 /* Owned, UTF-8, no embedded NUL. */
    unsigned length;
    char title[121],author[73];
    uint8_t *cover;                /* Optional one-bit bitmap, MSB left, 0 black. */
    const uint8_t *cover_tone;     /* Borrowed tail of cover, four bits per pixel. */
    unsigned width,height;
    doc_link_t *links;
    unsigned link_count;
    bool link_cut;
} document_t;
typedef enum {
    DOC_OK, DOC_IO, DOC_NOMEM, DOC_LIMIT, DOC_DAMAGED, DOC_LOCKED,
    DOC_CODEC, DOC_ENCODING, DOC_EMPTY, DOC_UNSUPPORTED
} doc_result_t;

doc_kind_t doc_format(const char *name);
const char *doc_label(doc_kind_t format);
const char *doc_message(doc_result_t result);
doc_result_t doc_window(const doc_source_t *src,doc_kind_t format,doc_window_t *part,document_t *out);
doc_result_t doc_read(const doc_source_t *src,doc_kind_t format,document_t *out);
/* During a shelf preview the foreground stays the sole owner of FatFs.
 * Check for input between bounded portions of the same read. A transient
 * input must stay latched through decoder cleanup and fallback attempts. */
typedef struct {
    bool (*requested)(void *ctx);
    void *ctx;
    bool stopped;
} doc_stop_t;
static inline bool doc_stopped(doc_stop_t *s){
    if(!s)return false;
    if(!s->stopped && s->requested && s->requested(s->ctx))s->stopped=true;
    return s->stopped;
}
doc_result_t doc_preview_until(const doc_source_t *src,doc_kind_t format,document_t *out,doc_stop_t *stop);
/* Bounded shelf lookup. Never constructs the text stream or changes
 * a bookmark. A successful result can have metadata without artwork. */
doc_result_t doc_preview(const doc_source_t *src,doc_kind_t format,document_t *out);
void doc_release(document_t *doc);
