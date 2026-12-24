#include "book.h"
#include "book_storage.h"
#include <stdio.h>
#include "ink_wrap.h"
#include "badge_core.h"
#include "storage.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef BOOK_HOST_TEST
#include <stdlib.h>
#define psram_malloc malloc
#define psram_free free
#else
#include <os/mem.h>
#endif

enum { MAX_FILE = 2 * 1024 * 1024, MIN_ROWS = 12, KEEP_ROWS = 2, LINE_BYTES = BOOK_LINE_CAP };
static const char *const slots[] = {"BOOK0.BIN", "BOOK1.BIN"};
#define BOOK_MAGIC UINT32_C(0x314b4d42)

typedef struct {
    uint32_t magic, generation, size, fingerprint;
    uint32_t position, bookmark, large, crc;
} record_t;

static struct {
    char *allocation;
    uint8_t *extra;
    unsigned extra_count;
    bool has_rare,has_marks;
    const uint8_t *data;
    uint32_t *pages,*headings;
    unsigned capacity,sections,toc;
    bool no_index,indexed;
    unsigned first, page, total;
    uint32_t media_epoch;
    int source_size, slot;
    bool dirty, detached, backward, original;
    char paths[2][13],name[COVER_TITLE+1];
    book_item_t item;
    doc_window_t window;
    unsigned marked_part,columns,rows;
    doc_link_t *links;
    unsigned link_count;
    bool link_cut;
    unsigned owned;
    record_t pos, saved;
    const char *error;
} reader;
#include "book_supplement.inc"


static unsigned rune_bytes(uint8_t first)
{
    if (first < 0x80) return 1;
    if (first < 0xe0) return 2;
    if (first < 0xf0) return 3;
    return 4;
}

/* Validate once at open. Every page and bookmark subsequently refers to a
 * code point boundary in this immutable buffer, never to a display glyph. */
static bool check_text(const uint8_t *data, unsigned length,unsigned *breaks,bool track)
{
    bool visible = false;
    for (unsigned i = 0; i < length;) {
        uint8_t c = data[i];
        if (c < 0x80) {
            if ((c < 32 && c != '\r' && c != '\n' && c != '\t') || c == 127) return false;
            if (c > 32) visible = true;
            if(c=='\n' || c=='\r')++*breaks;
            i++;
            continue;
        }
        if (c < 0xc2 || c > 0xf4) return false;
        unsigned bytes = rune_bytes(c);
        if (length - i < bytes) return false;
        for (unsigned j = 1; j < bytes; j++)
            if ((data[i + j] & 0xc0) != 0x80) return false;
        uint8_t second = data[i+1];
        if ((c == 0xe0 && second < 0xa0) || (c == 0xed && second >= 0xa0) ||
            (c == 0xf0 && second < 0x90) || (c == 0xf4 && second >= 0x90)) return false;
        /* Ordinary three-byte CJK cannot be a line break, space or
         * variation selector. Avoid decoding the same scalar twice. */
        if(c>=0xe4 && c<=0xe9){visible=true;i+=3;continue;}
        unsigned scalar=ink_scalar(data+i);
        if(track && (c==0xcc || c==0xcd))reader.has_marks=true;
        if(track && scalar>=0x20000 && scalar<=0x323af)reader.has_rare=true;
        if(ink_break(scalar))++*breaks;
        if(!ink_ignorable(scalar) && !ink_separator(scalar) && !ink_break(scalar))visible=true;
        i += bytes;
    }
    return visible;
}

bool book_valid_file(const uint8_t *data,unsigned n)
{
    if(!data || !n || n>MAX_FILE)return false;
    unsigned at=n>=3 && !memcmp(data,"\xef\xbb\xbf",3)?3u:0u,breaks=0;
    return check_text(data+at,n-at,&breaks,false);
}
static bool valid_text(const uint8_t *data,unsigned length,unsigned *breaks)
{return check_text(data,length,breaks,true);}
#include "book_card.inc"
#include "book_library.inc"

/* Keep the original 32-byte progress record. 0 and 1 are the historical
 * 24 and 32 px layouts. Each part index needs 12 bits (max 4096 parts).
 * The high six bits carry the rest of the typesetting choice. */
book_style_t book_style(void)
{
    unsigned c=reader.pos.large;
    if(c<2)return (book_style_t){c?32:24,16,32};
    c-=2;
    return (book_style_t){20+2*(c%9),8+4*(c/9%3),16+16*(c/27)};
}
unsigned book_pitch(book_style_t s){return s.size+s.space;}
unsigned book_columns(book_style_t s){return (480u-2u*s.margin)*2u/s.size;}
unsigned book_rows(book_style_t s){return (624u-s.size)/book_pitch(s)+1u;}
static unsigned style_code(book_style_t s)
{
    if(s.margin==32 && s.space==16 && (s.size==24 || s.size==32))return s.size==32;
    return 2+(s.size-20)/2+9*((s.space-8)/4)+27*((s.margin-16)/16);
}
/* Use the same wrapping code for measurement and emission. A newline exactly
 * after a full row belongs to that row; a second newline creates a blank row. */
static unsigned line_end(unsigned at, char *line)
{
    const uint8_t *text = reader.data;
    unsigned limit = reader.columns;
    if(reader.original && reader.item.kind!=DOC_TXT && (at==reader.first || text[at-1]=='\n') &&
       at+2<reader.pos.size && text[at]=='#'){
        unsigned p=at+1;
        if(reader.item.kind==DOC_MD)while(p<reader.pos.size && p-at<6 && text[p]=='#')p++;
        if(p+1<reader.pos.size && (text[p]==' ' || text[p]=='\t'))at=p+1;
    }
    unsigned used = 0, bytes = 0, begin = at;
    while (at < reader.pos.size) {
        uint8_t c = text[at];
        if (c == '\n' || c == '\r') {
            at++;
            if (c == '\r' && at < reader.pos.size && text[at] == '\n') at++;
            break;
        }
        if(c==0xe2 && ink_break(ink_scalar(text+at))){at+=3;break;}
        if((c==0xc2 || c==0xe2 || c==0xef || c==0xf0 || c==0xf3) && ink_ignorable(ink_scalar(text+at))){
            at+=rune_bytes(c);
            /* The invisible input has no corresponding bytes in line.
             * Do not carry text backwards across this boundary. */
            begin=at;
            continue;
        }
        unsigned n=rune_bytes(c);
        unsigned joined=reader.has_marks?ink_join_marks(text+at,text+reader.pos.size,&n):0;
        unsigned span = c == '\t' ? 2 - used % 2 : (c < 0x80 && !joined ? 1 : 2);
        if (used + span > limit) {
            unsigned cols;
            unsigned carry = ink_wrap_suffix(text+begin, at-begin, text+at, &cols);
            at -= carry;
            if (line) bytes -= carry;
            break;
        }
        if (line) {
            if(joined)bytes+=ink_emit_bmp((uint8_t*)line+bytes,joined);
            else if (c == '\t') {
                memset(line + bytes, ' ', span);
                bytes += span;
            } else {
                memcpy(line + bytes, text + at, n);
                bytes += n;
            }
        }
        at += n;
        if(joined)begin=at; /* Raw offsets now differ from emitted bytes. */
        used += span;
    }
    if (line) line[bytes] = '\0';
    return at;
}

static unsigned page_at(unsigned offset)
{
    unsigned lo = 0, hi = reader.total;
    while (hi - lo > 1) {
        unsigned mid = lo + (hi - lo) / 2;
        if (reader.pages[mid] <= offset) lo = mid;
        else hi = mid;
    }
    return lo;
}
static void locate(unsigned offset)
{
    reader.page = page_at(offset);
    reader.pos.position = offset;
}

#include "book_contents.inc"

/* Keep a short title with the start of its paragraph. Preserve the
 * density of a printed list of consecutive titles. A complete final
 * short paragraph can stay on the current page. */
static bool keep_heading(unsigned at,unsigned remaining)
{
    const uint8_t *p=reader.data;
    unsigned n=reader.pos.size,end,unused;
    if(!chapter_title(at,&end))return false;
    unsigned body=skip_blanks(end,12);
    if(body>=n)return false;
    if(p[body]=='\n'||p[body]=='\r'||ink_break(ink_scalar(p+body))){
        end=line_end(body,NULL);
        if(end>=n)return false;
    }
    if(chapter_title(end,&unused))return false;
    if(remaining==1)return true;
    unsigned second=line_end(at,NULL);
    return second<n && line_end(second,NULL)<n;
}

static uint32_t layout_generation;
uint32_t book_generation(void){return layout_generation;}
static void paginate(void)
{
    ++layout_generation;
    book_style_t style=book_style();
    reader.columns=book_columns(style);
    unsigned rows=reader.rows=book_rows(style);
    unsigned at = reader.first;
    reader.total = 0;
    while (at < reader.pos.size) {
        if(reader.total>=reader.capacity){reader.error="分页索引已满";break;}
        reader.pages[reader.total++] = at;
        for (unsigned row = 0; row < rows && at < reader.pos.size; row++){
            /* Empty lines carry no heading. Consume exactly one logical
             * break, including CR+LF, without entering the wrapper. */
            if(reader.data[at]=='\n'){++at;continue;}
            if(reader.data[at]=='\r'){
                if(++at<reader.pos.size && reader.data[at]=='\n')++at;
                continue;
            }
            if(rows-row<=KEEP_ROWS && keep_heading(at,rows-row))break;
            if(!reader.indexed && !reader.no_index)chapter_check(at);
            at = line_end(at, NULL);
        }
    }
    if(!reader.indexed)collapse_printed_contents();
    reader.indexed=true;
    locate(reader.pos.position);
}

static uint32_t checksum(const record_t *record)
{
    return badge_crc32(record, offsetof(record_t, crc));
}

static bool usable_offset(unsigned position)
{
    return position >= reader.first && position < reader.pos.size &&
           (reader.data[position] & 0xc0) != 0x80;
}

static unsigned record_size(void)
{
    return reader.window.count>1?reader.item.size:reader.pos.size;
}
static bool switch_to(unsigned index,int dir,const doc_link_t *expect);
static bool switch_part(unsigned index,int dir){return switch_to(index,dir,NULL);}
static void restore(void)
{
    record_t record;
    for (int slot = 0; slot < 2; slot++) {
        int size = storage_size(bookmark_path(slot));
        if (size == -1) continue;
        if (size < 0) {
            reader.error = "进度读取失败";
            continue;
        }
        if (size != (int)sizeof(record) || !storage_read(bookmark_path(slot), &record, sizeof(record)) ||
            record.magic != BOOK_MAGIC || record.crc != checksum(&record)) continue;
        if(reader.original && (record.size!=record_size() || record.fingerprint!=reader.pos.fingerprint))continue;
        reader.owned|=1u<<slot;
        if (reader.slot < 0 || (int32_t)(record.generation - reader.saved.generation) > 0) {
            reader.slot = slot;
            reader.saved = record;
        }
    }
    if (reader.slot < 0) return;
    const record_t *a = &reader.saved;
    reader.pos.generation = a->generation;
    if(a->size!=record_size() || a->fingerprint!=reader.pos.fingerprint)return;
    unsigned code=(a->large&1u)|((a->large>>26)<<1);
    if(code>82u)return;
    if(reader.window.count>1){
        unsigned index=(a->large>>1)&8191u,marked=(a->large>>14)&4095u;
        if(index>=reader.window.count || marked>=reader.window.count)return;
        if(index!=reader.window.index && !switch_part(index,0))return;
        if(!usable_offset(a->position))return;
        reader.pos.position=a->position;reader.pos.large=code;
        reader.pos.bookmark=a->bookmark;reader.marked_part=marked;
    }else if(!(a->large&0x03fffffeu) && usable_offset(a->position) &&
           (a->bookmark==UINT32_MAX || usable_offset(a->bookmark))){
        reader.pos=*a;reader.pos.large=code;
    }
}

static bool save(void)
{
    /* The current book is already in PSRAM. Even after removal the reader
     * stays usable, but must not overwrite another card's saved position. */
    reader.dirty=false;
    if(reader.media_epoch!=card_change_count())book_detach();
    if(reader.detached || (!reader.allocation && reader.source_size != -1))return false;
    int next = reader.slot == 0 ? 1 : 0;
    record_t record = reader.pos, check;
    record.large=(reader.pos.large&1u)|((reader.pos.large>>1)<<26);
    if(reader.window.count>1){
        /* The old binary record has spare bits in its boolean field.
         * Keep local byte offsets and pack the two window numbers here. */
        record.size=record_size();
        record.large|=(reader.window.index<<1)|(reader.marked_part<<14);
    }
    record.generation++;
    record.crc = checksum(&record);
    storage_read_begin();
    int target=reader.original?storage_size(bookmark_path(next)):-1;
    bool writable=!reader.original || target==-1 ||
        (target==(int)sizeof(record) && (reader.owned&(1u<<next)));
    bool match=writable && same_volume() &&
        (reader.slot<0 || (storage_read(bookmark_path(reader.slot),&check,sizeof(check)) &&
            !memcmp(&check,&reader.saved,sizeof(check))));
    storage_read_end();
    /* Keep write and verification on fresh mounts. Never let a cached
     * filesystem sector stand in for the independent verification read. */
    if (!match || reader.media_epoch!=card_change_count() ||
        !storage_write(bookmark_path(next), &record, sizeof(record)) ||
        reader.media_epoch!=card_change_count() ||
        !storage_read(bookmark_path(next), &check, sizeof(check)) ||
        memcmp(&record, &check, sizeof(check)) != 0) {
        reader.error = "进度未写入";
        return false;
    }
    reader.saved=record;
    reader.pos.generation=record.generation;reader.pos.crc=record.crc;
    reader.owned|=1u<<next;
    reader.slot = next;
    reader.error = NULL;
    return true;
}

static const char text_encoding_error[]="请使用 UTF-8 文本";
static const char *load_text(int length)
{
    if (length == -1) return "未找到 BOOK.TXT";
    if (length < 0) return "TF 卡不可用";
    if (length == 0) return "文件为空";
    if (length > MAX_FILE) return "文件超过 2 MiB";
    unsigned bytes = (unsigned)length;
    char *allocation = psram_malloc(bytes);
    if (!allocation) return "阅读内存不足";
    uint8_t *text=(uint8_t *)allocation;
    if (!storage_read("BOOK.TXT", text, bytes)) {
        psram_free(allocation);
        return "书籍读取失败";
    }
    return prepare_text(allocation,bytes);
}

static const char *prepare_text(char *allocation,unsigned bytes)
{
    uint8_t *text=(uint8_t *)allocation;
    unsigned first = bytes >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0 ? 3 : 0;
    unsigned breaks=0;
    if (!valid_text(text + first, bytes - first,&breaks)) {
        psram_free(allocation);
        return text_encoding_error;
    }
    /* Narrowest grid is 21 half-cells. A wrap may carry eight cells;
     * one source byte can occupy two cells. Explicit breaks cost one. */
    unsigned max_rows=breaks+(bytes-breaks)/6u+1u;
    if(max_rows>bytes)max_rows=bytes;
    unsigned pages=(max_rows+MIN_ROWS-KEEP_ROWS-1u)/(MIN_ROWS-KEEP_ROWS);
    unsigned slack=KEEP_ROWS*(bytes-breaks);
    unsigned possible=(max_rows+slack+MIN_ROWS-1u)/MIN_ROWS;
    reader.capacity=pages<possible?pages:possible;
    reader.pages=psram_malloc(reader.capacity*sizeof(uint32_t));
    if(!reader.pages){psram_free(allocation);return "阅读内存不足";}
    reader.first = first;
    reader.pos.size = bytes;
    reader.allocation = allocation;
    reader.data = text;
    return NULL;
}

/* Only replace the live layout after the next window has been checked.
 * Retain the previous page on card removal, OOM, or a corrupt chapter. */
static bool switch_to(unsigned index,int dir,const doc_link_t *expect)
{
    if(reader.detached || reader.media_epoch!=card_change_count())return false;
    document_t doc={0};
    /* The live front stays attached to the book across segment changes. */
    doc_window_t next={.index=index,.skip_cover=true};
    doc_result_t result;
    storage_read_begin();
    do{
        result=storage_window(&reader.item,&next,&doc);
        if(result!=DOC_EMPTY || !dir || next.index+(unsigned)dir>=reader.window.count)break;
        next.index+=dir;
    }while(true);
    storage_read_end();
    if(result!=DOC_OK || next.identity!=reader.window.identity ||
       next.count!=reader.window.count || reader.media_epoch!=card_change_count()){
        reader.error=result==DOC_OK?"换卡后请重开":doc_message(result);
        doc_release(&doc);return false;
    }
    if(expect){
        bool found=false;
        for(unsigned i=0;i<doc.link_count;i++){
            const doc_link_t *v=doc.links+i;
            if(v->part==index && v->member==expect->member &&
               !strcmp(v->fragment,expect->fragment) && v->offset<doc.length){
                unsigned at=v->offset;
                while(at<doc.length && (doc.text[at]=='\r' || doc.text[at]=='\n'))at++;
                if(at<doc.length && (doc.text[at]&0xc0)!=0x80){found=true;break;}
            }
        }
        if(!found){doc_release(&doc);return false;}
    }
    char *prev=reader.allocation;
    uint32_t *old_pages=reader.pages;
    unsigned old_capacity=reader.capacity;
    const char *error=prepare_text((char*)doc.text,doc.length);
    doc.text=NULL;
    if(error){
        doc_release(&doc);
        reader.error=error;reader.pages=old_pages;reader.capacity=old_capacity;
        return false;
    }
    psram_free(old_pages);psram_free(prev);
    if(reader.links)psram_free(reader.links);
    reader.links=doc.links;doc.links=NULL;
    reader.link_count=doc.link_count;reader.link_cut=doc.link_cut;
    doc_release(&doc);
    reader.window=next;
    reader.no_index=reader.indexed=false;
    reader.sections=reader.toc=0;
    reader.pos.position=reader.first;
    reader.error=NULL;
    return true;
}
bool book_seek_part(unsigned part)
{
    if(!part || part>reader.window.count || reader.detached)return false;
    if(part==reader.window.index+1u)return true;
    if(!switch_part(part-1u,0))return false;
    paginate();
    reader.dirty=true;
    return reader.total!=0;
}
#include "book_links.inc"
unsigned book_part(void){return reader.window.index+1u;}
unsigned book_parts(void){return reader.window.count;}

void book_open(void)
{
    book_close();
    reader.slot = -1;
    reader.media_epoch=card_change_count();
    storage_read_begin();
    reader.original=!legacy_item(choice);
    if(reader.original){
        reader.item=library[choice];
        reader.source_size=(int)reader.item.size;
        reader.error=load_document();
    }else{
        reader.source_size=storage_size("BOOK.TXT");
        reader.error=load_text(reader.source_size);
        if(listed && reader.error && reader.source_size>0 &&
           (reader.source_size>MAX_FILE || reader.error==text_encoding_error) &&
           (unsigned)reader.source_size==library[choice].size){
            reader.original=true;
            reader.item=library[choice];
            reader.has_marks=reader.has_rare=false;
            reader.error=load_document();
        }
    }
    if (!reader.allocation) {
        /* No fallback text or stale bookmarks without a valid volume. */
        storage_read_end();
        return;
    }
    reader.pos.magic = BOOK_MAGIC;
    reader.pos.fingerprint=reader.window.count>1?
        reader.window.identity^reader.item.modified:badge_crc32(reader.data,reader.pos.size);
    if(!reader.original)card_verify_open(reader.pos.fingerprint);
    if(*front.title && (reader.original || reader.pos.size==front.bytes))strcpy(reader.name,front.title);
    bookmark_paths();
    reader.pos.position = reader.first;
    reader.pos.bookmark = UINT32_MAX;
    if(!reader.original && reader.has_rare)load_extra();
    if (!reader.error) restore();
    storage_read_end();
    paginate();
    if(reader.media_epoch!=card_change_count())book_detach();
}

bool book_pending(void){return reader.dirty;}
bool book_flush(void){return !reader.dirty || save();}
void book_detach(void)
{
    if(!reader.total)return;
    reader.dirty=false;
    if(!reader.detached)++layout_generation;
    reader.detached=true;
    reader.error="换卡后请重开";
}
void book_close(void)
{
    remember_volume();
    (void)book_flush();
    if(reader.links)psram_free(reader.links);
    if(reader.extra)psram_free(reader.extra);
    if(reader.headings)psram_free(reader.headings);
    if(reader.allocation){
        psram_free(reader.pages);
        psram_free(reader.allocation);
    }
    ++layout_generation;
    memset(&reader, 0, sizeof(reader));
}

void book_turn_deferred(int delta)
{
    if (!reader.total) return;
    int64_t next = (int64_t)reader.page + delta;
    if(reader.window.count>1 && (next<0 || next>=reader.total)){
        int dir=next<0?-1:1;
        unsigned target=reader.window.index+dir;
        if(target<reader.window.count){
            int64_t within=dir>0?next-reader.total:next;
            if(!switch_part(target,dir))return;
            paginate();
            if(!reader.total)return;
            next=dir>0?within:reader.total+within;
            reader.backward=dir<0;
            reader.dirty=true;
        }
    }
    if (next < 0) next = 0;
    if (next >= reader.total) next = reader.total - 1;
    if ((unsigned)next == reader.page) return;
    reader.backward=(unsigned)next<reader.page;
    reader.page = (unsigned)next;
    reader.pos.position = reader.pages[reader.page];
    reader.dirty=!reader.detached && (reader.allocation || reader.source_size==-1);
}

void book_turn(int delta)
{
    book_turn_deferred(delta);
    (void)book_flush();
}

bool book_apply_style(book_style_t s)
{
    if(!reader.total || s.size<20 || s.size>36 || (s.size&1) ||
       s.space<8 || s.space>16 || s.space%4 ||
       s.margin<16 || s.margin>48 || s.margin%16)return false;
    if(reader.pos.large==style_code(s))return true;
    reader.pos.large=style_code(s);
    paginate();
    reader.dirty=!reader.detached && (reader.allocation || reader.source_size==-1);
    return true;
}
void book_preview_lines(book_style_t style,void (*emit)(unsigned,const char *))
{
    if(!reader.total || !emit || style.size<20 || style.size>36 || style.margin>48)return;
    unsigned old=reader.columns,at=reader.pages[reader.page];
    reader.columns=book_columns(style);
    for(unsigned i=0;i<3 && at<reader.pos.size;i++){
        char line[BOOK_LINE_CAP];
        at=line_end(at,line);
        emit(i,line);
    }
    reader.columns=old;
}
bool book_running_title(char out[BOOK_LINE_CAP])
{
    out[0]=0;
    if(!reader.total)return false;
    unsigned pos=reader.pages[reader.page],heading=book_first_section(book_page());
    if(heading<reader.sections && reader.headings[heading]==pos)heading++;
    if(heading)book_section(heading-1,out);
    if(book_from_publisher() && reader.link_count){
        unsigned at=0;
        for(unsigned i=0;i<reader.link_count;i++){
            const doc_link_t *v=reader.links+i;
            unsigned p=link_offset(v);
            if(p<=pos && p+1>at && (!heading || p>=reader.headings[heading-1])){
                strcpy(out,v->label);at=p+1;
            }
        }
    }
    return out[0]!=0;
}
void book_resize_deferred(void)
{
    (void)book_apply_style((book_style_t){book_large()?24:32,16,32});
}
void book_resize(void)
{
    book_resize_deferred();
    (void)book_flush();
}

bool book_mark(void)
{
    if (!reader.total) return false;
    uint32_t old = reader.pos.bookmark;
    unsigned previous=reader.marked_part;
    reader.marked_part=reader.window.index;
    reader.pos.bookmark = reader.pos.position;
    if (save()) return true;
    reader.marked_part=previous;
    reader.pos.bookmark = old;
    return false;
}

bool book_jump_deferred(void)
{
    if (!reader.total) return false;
    if (reader.pos.bookmark == UINT32_MAX) {
        if (reader.allocation || reader.source_size == -1) reader.error = "尚未保存书签";
        return false;
    }
    if(reader.marked_part!=reader.window.index){
        if(reader.marked_part>=reader.window.count || !switch_part(reader.marked_part,0))return false;
        paginate();
    }
    if(!usable_offset(reader.pos.bookmark))return false;
    locate(reader.pos.bookmark);
    reader.dirty=!reader.detached && (reader.allocation || reader.source_size==-1);
    return true;
}
bool book_jump(void)
{
    if(!book_jump_deferred())return false;
    (void)book_flush();
    return true;
}

uint32_t book_text_crc(void){return reader.total?reader.pos.fingerprint:0;}
unsigned book_page(void) { return reader.total ? reader.page + 1 : 0; }
unsigned book_total(void) { return reader.total; }
bool book_large(void) { return book_style().size>=32; }
bool book_has_mark(void){return reader.total && reader.pos.bookmark!=UINT32_MAX;}
bool book_marked_here(void)
{
    return book_has_mark() && reader.marked_part==reader.window.index &&
           usable_offset(reader.pos.bookmark) && page_at(reader.pos.bookmark)==reader.page;
}
unsigned book_progress(void)
{
    /* Per-part page progress, never pretend that EPUB spine items are equal. */
    return reader.total?(unsigned)((uint64_t)(reader.page+1)*100u/reader.total):0;
}
bool book_external(void) { return reader.allocation != NULL; }
const char *book_error(void) { return reader.error; }

void book_lines(void (*emit)(unsigned row, const char *utf8))
{
    if (!reader.total || !emit) return;
    unsigned at = reader.pages[reader.page];
    unsigned rows=reader.rows;
    unsigned end=reader.page+1<reader.total?reader.pages[reader.page+1]:reader.pos.size;
    char line[LINE_BYTES];
    for (unsigned row = 0; row < rows && at < end; row++) {
        at = line_end(at, line);
        emit(row, line);
    }
}

bool book_plan(book_plan_t *next)
{
    if(!next || reader.total<2 || reader.detached)return false;
    unsigned i=reader.page;
    if(i && (reader.backward || i+1==reader.total))--i;
    else ++i;
    unsigned end=i+1==reader.total?reader.pos.size:reader.pages[i+1];
    unsigned at=reader.pages[i];
    if(at>=end || end>reader.pos.size || !usable_offset(at))return false;
    /* Skip expensive lookahead through pathological runs of invisible
     * characters. Normal mixed non-BMP text needs at most 16 * 70 bytes. */
    if(end-at>4096u)return false;
    *next=(book_plan_t){layout_generation,i+1,at,end,0};
    return true;
}
bool book_plan_line(book_plan_t *next,char text[BOOK_LINE_CAP])
{
    if(!next || !text || next->generation!=layout_generation ||
       !next->target || next->target>reader.total || next->at>=next->end ||
       next->end>reader.pos.size || next->row>=reader.rows ||
       !usable_offset(next->at))return false;
    unsigned off=line_end(next->at,text);
    if(off<=next->at || off>next->end)return false;
    next->at=off;
    ++next->row;
    return true;
}
