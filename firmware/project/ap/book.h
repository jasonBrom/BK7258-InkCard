#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Single reader, owned by the UI task. Page numbers are one-based while
 * callback row numbers are zero-based. The line is valid until emit returns. */
enum { BOOK_FRONT=512, COVER_WIDTH=384, COVER_HEIGHT=400,
       COVER_HEADER=28, COVER_TITLE=120, COVER_AUTHOR=72,
       COVER_LIMIT=COVER_HEADER+COVER_TITLE+COVER_AUTHOR+COVER_WIDTH/8*COVER_HEIGHT };
typedef struct {
    unsigned bytes,width,height;
    const uint8_t *pixels;
    bool custom,invalid;
    char title[COVER_TITLE+1],author[COVER_AUTHOR+1];
} book_card_t;
void book_catalog(const uint8_t *head,int length);
const book_card_t *book_card(void);
const char *book_name(void);
bool book_valid_file(const uint8_t *data,unsigned length);
void book_scan(void);
unsigned book_count(void);
unsigned book_revision(void);
bool book_list_cut(void);
unsigned book_choice(void);
const char *book_list_title(unsigned i);
const char *book_list_kind(unsigned i);
const char *book_list_path(unsigned i);
unsigned book_list_bytes(unsigned i);
enum { BOOK_PREVIEW_READ=1, BOOK_PREVIEW_IMAGE=2, BOOK_PREVIEW_MORE=4, BOOK_PREVIEW_DRAW=8 };
const book_card_t *book_jacket(unsigned i);
unsigned book_recent_page(unsigned i,unsigned *total);
unsigned book_jacket_step(unsigned focus,unsigned rows);
bool book_show_front(unsigned index);
bool book_select(unsigned index);
void book_open(void);
void book_close(void);
void book_turn(int delta);
void book_turn_deferred(int delta);
bool book_pending(void);
bool book_flush(void);
void book_detach(void);
void book_resize(void);
void book_resize_deferred(void);
bool book_jump_deferred(void);
bool book_mark(void);
bool book_jump(void);
unsigned book_part(void);
unsigned book_parts(void);
bool book_seek_part(unsigned part);
unsigned book_page(void);
uint32_t book_text_crc(void);
unsigned book_total(void);
bool book_large(void);
bool book_external(void);
unsigned book_extra_count(void);
const uint8_t *book_extra_tile(unsigned codepoint);
const char *book_error(void);
void book_lines(void (*emit)(unsigned row, const char *utf8));

/* Read-only cursor for one neighbouring page. Invalidated by repagination,
 * reopening or card detachment. Never changes the bookmark or current page. */
enum { BOOK_LINE_CAP=69 };
unsigned book_sections(void);
bool book_partial_index(void);
unsigned book_section(unsigned index,char title[BOOK_LINE_CAP]);
unsigned book_first_section(unsigned page);
typedef struct {
    uint32_t generation;
    unsigned target,at,end,row;
} book_plan_t;
uint32_t book_generation(void);
bool book_plan(book_plan_t *next);
bool book_plan_line(book_plan_t *next,char text[BOOK_LINE_CAP]);
