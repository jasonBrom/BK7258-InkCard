#pragma once
#include "board_io.h"
#define TAG_CONNECT "inkcard://connect"
/* The installed FM11NT082C is a Type 2 tag, not a reader for other cards.
 * CC E1 10 6D advertises 872 bytes. For contact writes we only use pages
 * 4..15, covered by the two static lock bytes. Longer records can be read,
 * but must be edited via an NFC-capable phone following the tag CC. */
enum { TAG_READ_MAX=872,TAG_WRITE_MAX=48,TAG_TEXT_MAX=38,TAG_URL_MAX=48,TAG_RECORDS=16 };
enum { TAG_UNKNOWN,TAG_BLANK,TAG_TEXT,TAG_URI,TAG_BUNDLE };
enum { TAG_OK,TAG_IO,TAG_LOCKED,TAG_CHANGED,TAG_RESTORED,TAG_UNCERTAIN,TAG_SAME,TAG_POWER };
typedef struct {
    uint8_t guard[21],raw[TAG_WRITE_MAX];
    /* UTF-16 BMP can expand to three UTF-8 bytes. Allow for a short
     * URI replacing one prefix byte with up to 12 ASCII characters. */
    char value[TAG_READ_MAX/2*3+7*TAG_RECORDS+16];
    struct {uint16_t offset;uint8_t kind,pages;} item[TAG_RECORDS];
    unsigned kind,bytes,records;
    uint32_t epoch;
    bool online,writable;
} tag_record_t;
typedef struct {
    tag_record_t current;
    uint8_t proposal[TAG_WRITE_MAX];
    char preview[TAG_URL_MAX+1];
    unsigned kind,page,pages,outcome,source;
    uint32_t expires;
    bool stale;
} tag_ui_t;
enum {TAG_LINES=10,TAG_LINE_BYTES=69};
unsigned tag_item_at(const tag_record_t *r,unsigned *page);
unsigned tag_pages(const tag_record_t *r);
bool tag_line(const char **text,char *dst);
unsigned tag_text_pages(const char *p);
uint32_t tag_header_check(void);
bool tag_read(tag_record_t *r);
bool tag_encode(uint8_t out[TAG_WRITE_MAX],unsigned kind,const char *content);
unsigned tag_commit(const tag_record_t *prior,const uint8_t proposal[TAG_WRITE_MAX]);
bool tag_decode(tag_record_t *r,const uint8_t *memory,unsigned size);
bool tag_read_bytes(unsigned reg,uint8_t *dst,unsigned n);
bool tag_write_page(unsigned reg,const uint8_t *src,uint32_t epoch);
uint32_t nfc_field_epoch(void);
