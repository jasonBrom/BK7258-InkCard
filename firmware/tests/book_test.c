/* Build with -DBOOK_HOST_TEST, project/ap/book.c and project/ap/badge_core.c. */
#include "book.h"
#include "storage.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *source;
static int length = -1, sizes[2] = {-1, -1};
static uint8_t slots[2][32];
static bool card = true, short_read, torn_write;
static unsigned writes;
static unsigned groups,swap_count;
static uint8_t extra[24+2*80];
static int extra_size=-1;
static unsigned requested;
static bool fail_extra;
uint32_t card_change_count(void){return swap_count;}
void storage_read_begin(void){assert(!groups);groups++;}
void storage_read_end(void){assert(groups==1);groups--;}
static char rows[16][69];
static unsigned emitted;

static int index_of(const char *name)
{
    if (!strcmp(name, "BOOK0.BIN")) return 0;
    assert(!strcmp(name, "BOOK1.BIN"));
    return 1;
}

int storage_size(const char *name)
{
    if (!card) return -2;
    if (!strcmp(name, "BOOK.TXT")) return length;
    if (!strcmp(name, "BOOK.MI3")){assert(groups);requested++;return extra_size;}
    return sizes[index_of(name)];
}

int storage_head(const char *name,void *dst,unsigned cap)
{
    int n=storage_size(name);
    if(n>0 && !strcmp(name,"BOOK.TXT"))memcpy(dst,source,(unsigned)n<cap?(unsigned)n:cap);
    return n;
}

bool storage_read(const char *name, void *out, unsigned bytes)
{
    if (!card || storage_size(name) != (int)bytes) return false;
    if (!strcmp(name, "BOOK.TXT")) {
        if (short_read) return false;
        memcpy(out, source, bytes);
    } else if (!strcmp(name,"BOOK.MI3")){
        if(fail_extra)return false;
        assert(bytes<=sizeof extra);
        memcpy(out,extra,bytes);
    } else {
        memcpy(out, slots[index_of(name)], bytes);
    }
    return true;
}

bool storage_write(const char *name, const void *data, unsigned bytes)
{
    if (!card) return false;
    int slot = index_of(name);
    writes++;assert(bytes == sizeof(slots[slot]));
    sizes[slot] = torn_write ? 7 : (int)bytes;
    memcpy(slots[slot], data, (size_t)sizes[slot]);
    return !torn_write;
}

static void emit(unsigned row, const char *line)
{
    assert(row == emitted++ && row < (book_large() ? 13u : 16u));
    assert(strlen(line) < sizeof(rows[row]));
    strcpy(rows[row], line);
}

static void read_page(void)
{
    emitted = 0;
    memset(rows, 0, sizeof(rows));
    book_lines(emit);
    assert(emitted);
}

static void open_text(const char *text)
{
    source = text;
    length = (int)strlen(text);
    book_open();
}

static void le32(uint8_t *p,uint32_t n){
    for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));
}
static void sign_extra(void){
    for(unsigned j=0;j<2;j++)le32(extra+20+j*80+76,badge_crc32(extra+20+j*80,76));
    le32(extra+sizeof(extra)-4,badge_crc32(extra,sizeof(extra)-4));
}
static void book_extra(void){
    static const char text[]="𠮷野家的𰻞𰻞面。";
    open_text("无需补充字形。");assert(!requested && !book_extra_count());
    open_text("晴☀️  👍🏻　𠮷\U000E0100，今天出发。");
    read_page();assert(!strcmp(rows[0],"晴☀  👍　𠮷，今天出发。"));
    open_text("一二三四五六七八九十一二三四五六𠮷\U000E0100，八。");
    read_page();assert(strlen(rows[0])<=68 && strlen(rows[1])<=68);
    assert(requested && !groups);
    memcpy(extra,"INKMI3\r\n",8);
    le32(extra+8,strlen(text));le32(extra+12,badge_crc32(text,strlen(text)));le32(extra+16,2);
    le32(extra+20,0x20bb7);le32(extra+100,0x30ede);
    extra[28]=8;extra[110]=0x20;
    sign_extra();
    extra_size=sizeof extra;
    open_text(text);assert(book_extra_count()==2);
    assert(!book_extra_tile(0x20bb6) && !book_extra_tile(0x61) && !book_extra_tile(0x323b0));
    assert(book_extra_tile(0x20bb7)[4]==8 && book_extra_tile(0x30ede)[6]==0x20);
    uint8_t *p=(uint8_t*)book_extra_tile(0x20bb7);p[4]^=1;
    assert(!book_extra_tile(0x20bb7) && book_extra_tile(0x30ede));
    open_text("不同书籍的𠮷。");assert(!book_extra_count() && book_external());
    for(unsigned j=0;j<sizeof extra;j++){
        extra[j]^=0x40;open_text(text);extra[j]^=0x40;
        assert(!book_extra_count() && book_external() && !book_error());
    }
    extra[24]=1;sign_extra();open_text(text);assert(!book_extra_count());
    extra[24]=0;extra[28]=0;sign_extra();open_text(text);assert(!book_extra_count());
    extra[28]=8;le32(extra+100,0x20bb7);sign_extra();open_text(text);assert(!book_extra_count());
    le32(extra+100,0x30ede);sign_extra();fail_extra=true;open_text(text);assert(!book_extra_count());
    fail_extra=false;extra_size=81945;open_text(text);assert(!book_extra_count());
    extra_size=81944;fail_extra=true;open_text(text);assert(!book_extra_count());
    extra_size=0x7fffffff;open_text(text);assert(!book_extra_count());
    extra_size=sizeof extra;fail_extra=false;open_text(text);assert(book_extra_count()==2);
    book_detach();assert(book_extra_tile(0x20bb7));book_close();
    assert(!book_extra_tile(0x20bb7) && !book_extra_count() && !groups);
    extra_size=-1;
    puts("PASS per-book MiSans L3, 184 byte corruptions, stale book, cell CRC, bounds, card removal, selectors");
}

static void contents(void)
{
    char title[BOOK_LINE_CAP];
    open_text("\xef\xbb\xbf序言\r\n　 第一章 山上\r\n# 甲乙\n##  𠮷野家\n###### Ants\n"
              "#\n#  \n#a\nx 第三章\n\u200c普通一行\n第章\n第三季\ncHAPTER iv. END\n"
              "chapter is a word\nCHAPTER 3 𠮷\n\t第 １２ 回 湖畔\u2028第十三節   路\n"
              "### 一二三四五六七八九十甲乙丙丁戊己庚辛壬癸一二三四五六七八九十\n"
              "### 1234567890123456789012345678901234567890123456789012345678901234567890\n尾聲");
    assert(book_sections()==11 && !book_partial_index());
    assert(book_section(1,title)==1 && !strcmp(title,"第一章 山上"));
    assert(book_section(3,title)==1 && !strcmp(title,"𠮷野家"));
    assert(book_section(5,title)==1 && !strcmp(title,"cHAPTER iv. END"));
    assert(book_section(7,title)==1 && !strcmp(title,"第 １２ 回 湖畔"));
    assert(book_section(8,title) && !strcmp(title,"第十三節 路"));
    assert(book_section(9,title) && strlen(title)==((BOOK_LINE_CAP-1)/3)*3);
    assert(!book_section(11,title) && !title[0]);
    assert(book_first_section(1)==0 && book_first_section(book_total()+1)==11);
    unsigned n=book_total();
    book_resize();assert(book_total()>=n && book_sections()==11);
    assert(book_section(10,title)==book_total() && !strcmp(title,"尾聲"));
    book_close();
    unsigned limit=240000;
    char *p=malloc(limit);assert(p);char *w=p;
    for(unsigned i=0;i<4102;i++)w+=sprintf(w,"## 第%d章\n",i);
    assert((size_t)(w-p)<limit);
    open_text(p);assert(book_sections()==4096 && book_partial_index());
    for(unsigned i=0;i<4096;i++){
        unsigned pg=book_section(i,title);
        assert(pg==i/16+1 && book_first_section(pg)==i/16*16);
    }
    book_resize();assert(book_section(4095,title)==4095/13+1 && book_sections()==4096);
    book_close();free(p);
    /* A wrapped fragment that happens to start with 第…章 is not a heading. */
    open_text("0123456789012345678901234567890123第八章\n普通句子。");
    assert(!book_sections());book_close();
    open_text("第一章 松风\n正文一\n第二章 水声\n正文二\nTable of Contents\n第一章 松风\n第二章 水声\n");
    assert(book_sections()==2);book_close();
    open_text("# 第一章 松风\n正文一\n# 第二章 水声\n正文二\n# Table of Contents\n第一章 松风\n第二章 水声");
    assert(book_sections()==2);book_close();
    open_text("目录\n第一章 松风\n第二章 水声\n第一章 松风\n正文一\n第二章 水声\n正文二");
    assert(book_sections()==2);book_close();
    open_text("第一章 松风\n正文一\n第二章 水声\n正文二\n第一章 松风\n第二章 水声");
    assert(book_sections()==4);book_close();
    open_text("第一章 松风\n正文一\n第二章 水声\n正文二\n目录\n第一章 松风\n第二章 新章");
    assert(book_sections()==4);book_close();
    puts("PASS Kindle printed TOC at either end, exact matches, repeated titles retained");
    puts("PASS Chinese and Markdown chapters, Roman numbers, bounded 4096-item index and reflow");
}

static void keep_titles(void)
{
    static const char *const headings[]={"# Heading","第二章 山外","  Chapter III","序言"};
    static const char *const endings[]={"\r\n","\n","\r","\u2028","\u2029"};
    char input[256],preview[BOOK_LINE_CAP],name[BOOK_LINE_CAP];
    for(unsigned large=0;large<2;large++)for(unsigned gap=1;gap<=2;gap++){
        unsigned max=large?13:16;
        for(unsigned k=0;k<4;k++)for(unsigned e=0;e<5;e++){
            const char *br=endings[e];
            memset(input,'\n',max-gap);
            snprintf(input+max-gap,sizeof(input)-(max-gap),"%s%sbody%snext",headings[k],br,br);
            sizes[0]=sizes[1]=-1;
            open_text(input);
            if(large)book_resize();
            read_page();
            assert(emitted==max-gap && book_total()==2);
            assert(book_sections()==1 && book_section(0,name)==2);
            book_plan_t next;assert(book_plan(&next));
            const char *lines[]={headings[k],"body","next"};
            for(unsigned j=0;j<3;j++){
                assert(book_plan_line(&next,preview));
                assert(!strcmp(preview,lines[j]));
            }
            assert(!book_plan_line(&next,preview));
            book_turn(1);
            read_page();
            assert(emitted==3);
            for(unsigned j=0;j<3;j++)assert(!strcmp(rows[j],lines[j]));
            assert(book_mark());book_turn(-1);
            assert(book_plan(&next));
            unsigned count=0;
            while(book_plan_line(&next,preview))count++;
            assert(count==3 && book_jump() && book_page()==2);
            assert(book_plan(&next));count=0;
            while(book_plan_line(&next,preview))count++;
            assert(count==max-gap);
            book_resize();book_resize();
            assert(book_page()==2);
            book_close();
            open_text(input);
            assert(book_large()==large && book_page()==2);
            read_page();assert(emitted==3 && !strcmp(rows[1],"body"));
            book_close();
        }
    }
    memset(input,'\n',14);strcpy(input+14,"第一章\nlast");
    open_text(input);read_page();
    assert(book_total()==1 && emitted==16 && !strcmp(rows[15],"last"));book_close();
    strcpy(input+14,"第二章\n\nlast");
    open_text(input);read_page();assert(emitted==14 && book_total()==2);
    book_turn(1);read_page();assert(emitted==3 && !strcmp(rows[0],"第二章") && !strcmp(rows[2],"last"));
    book_close();
    puts("PASS 80 title breaks, title list, EOF, bookmarks, exact reflow and lookahead");
}

int main(void)
{
    book_open();
    assert(!book_external() && book_error() && !book_page() && !book_total() && !book_sections());
    book_close();
    book_close();
    assert(book_page() == 0 && book_total() == 0 && !book_mark() && !book_jump());
    book_turn(1);
    book_resize();

    book_extra();
    open_text("Lu\xcc\x88\xcc\x8c" "e\xcc\x81 ǚ\n"
              "甲乙丙丁戊己庚辛壬癸一二三四五六" "a\xcc\x84" "山\n"
              "甲乙丙丁戊己庚辛壬癸一二三四五六" "X" "e\xcc\x81" "山");
    read_page();
    assert(emitted==5 && !strcmp(rows[0],"Lǚé ǚ"));
    assert(!strcmp(rows[1],"甲乙丙丁戊己庚辛壬癸一二三四五六ā") && !strcmp(rows[2],"山"));
    assert(!strcmp(rows[3],"甲乙丙丁戊己庚辛壬癸一二三四五六") && !strcmp(rows[4],"Xé山"));
    puts("PASS decomposed Pinyin, combined accents on the last column and unchanged positions");
    open_text("\xef\xbb\xbf中文 ABC\r\n\r\nSecond\rLast\n");
    assert(book_external() && !book_error());
    read_page();
    assert(emitted == 4 && !strcmp(rows[0], "中文 ABC") && !rows[1][0]);
    assert(!strcmp(rows[2], "Second") && !strcmp(rows[3], "Last"));
    open_text("1234567890123456789012345678901234\n"
              "一二三四五六七八九十一二三四五六七\n"
              "123456789012345678901234567890123文\nC\tD");
    read_page();
    assert(emitted == 5 && strlen(rows[0]) == 34 && strlen(rows[1]) == 51);
    assert(strlen(rows[2]) == 33 && !strcmp(rows[3], "文") && !strcmp(rows[4], "C D"));
    open_text("🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿");
    read_page();
    assert(emitted == 2 && strlen(rows[0]) == 68 && strlen(rows[1]) == 4);
    book_resize();
    read_page();
    assert(strlen(rows[0]) == 52 && strlen(rows[1]) == 20);

    open_text("一二三四五六七八九十一二三四五六七，八。\n"
              "一二三四五六七八九十一二三四五六《画册》\n"
              "一二三四五六七八九十一二三四五NFCbytes");
    read_page();
    assert(emitted==6 && !strcmp(rows[1],"七，八。") && !strcmp(rows[3],"《画册》"));
    assert(!strcmp(rows[5],"NFCbytes"));

    char lines[1024] = {0};
    for (int i = 0; i < 70; i++) snprintf(lines + i * 4, 5, "%03d\n", i);
    open_text(lines);
    assert(book_page() == 1 && book_total() == 5 && !book_large());
    assert(!book_jump() && book_error());
    book_turn(-1);
    assert(book_page() == 1);
    book_turn(2);
    assert(book_page() == 3 && !book_error() && book_mark());
    read_page();
    assert(!strcmp(rows[0], "032"));
    book_resize();
    assert(book_large() && book_page() == 3 && book_total() == 6);
    read_page();
    assert(!strcmp(rows[6], "032") && emitted == 13);
    book_turn(INT_MAX);
    assert(book_page() == 6);
    book_close();
    book_open();
    assert(book_large() && book_page() == 6 && book_jump() && book_page() == 3);
    book_resize();
    assert(!book_large() && book_page() == 3);
    book_turn(INT_MIN);
    assert(book_page() == 1);
    torn_write = true;
    book_turn(1);
    assert(book_page() == 2 && book_error() && !book_mark());
    torn_write = false;
    book_open();
    assert(book_page() == 1 && book_jump() && book_page() == 3);
    card = false;
    book_turn(1);
    read_page();
    assert(book_external() && book_page() == 4 && book_error() && !book_mark());
    assert(!strcmp(rows[0], "048"));
    card = true;
    book_open();
    assert(book_page() == 3);
    lines[0] = 'A';
    book_open();
    assert(book_page() == 1 && !book_jump()); /* same length, different content */
    assert(book_mark());
    book_turn(1);
    slots[0][3] ^= 1;
    slots[1][3] ^= 1;
    book_open();
    assert(book_page() == 1 && !book_jump());

    const char *invalid[] = {"", "   \r\n", "\xf0\x80\x80\x80", "\xed\xa0\x80",
                             "\xff", "\xfe", "\xe6\x9c", "\xc1\xbf", "\xef\xbb\xbf"};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        open_text(invalid[i]);
        assert(!book_external() && book_error());
    }
    short_read = true;
    open_text("Valid text");
    assert(!book_external() && book_error());
    short_read = false;
    card = false;
    book_open();
    assert(!book_external() && book_error() && !book_mark());
    card = true;
    length = 2 * 1024 * 1024 + 1;
    book_open();
    assert(!book_external() && book_error());
    length--;
    char *maximum = malloc((size_t)length);
    assert(maximum);
    memset(maximum, '\n', (size_t)length);
    maximum[length - 1] = 'Z';
    source = maximum;
    book_open();
    assert(book_external() && book_total() == (unsigned)(length + 15) / 16);
    book_resize();
    assert(book_total() == (unsigned)(length + 12) / 13);
    book_turn(INT_MAX);
    read_page();
    assert(!strcmp(rows[emitted-1], "Z"));
    book_close();
    free(maximum);
    open_text(lines);
    unsigned before=writes;
    book_turn_deferred(1);book_turn_deferred(1);book_turn_deferred(1);
    assert(book_page()==4 && writes==before && book_pending());
    assert(book_flush() && writes==before+1 && !book_pending());
    assert(book_flush() && writes==before+1);
    book_turn_deferred(-2);book_close();
    open_text(lines);assert(book_page()==2 && writes==before+2);
    book_turn_deferred(1);book_detach();book_close();
    assert(writes==before+2);
    open_text(lines);book_turn_deferred(1);
    swap_count+=2; /* Same capacity and same CD signal after a fast swap. */
    assert(!book_flush() && book_error() && !book_pending());
    book_close();assert(writes==before+2 && !groups);
    puts("PASS book turn coalescing, idle checkpoint, exit and card-swap invalidation");
    contents();
    keep_titles();
    static char paragraphs[12000];
    for(unsigned i=0;i<180;i++)strcat(paragraphs,"细调字号与边距 abc 中文测试 123\n");
    open_text(paragraphs);
    assert(!book_apply_style((book_style_t){21,12,16}));
    assert(!book_apply_style((book_style_t){20,16,80}));
    book_turn(1);assert(book_mark());
    for(unsigned size=20;size<=36;size+=2)
    for(unsigned gap=8;gap<=16;gap+=4)
    for(unsigned margin=16;margin<=48;margin+=16){
        book_style_t style={size,gap,margin};
        assert(book_apply_style(style) && book_jump() && book_flush());
        unsigned page=book_page(),total=book_total();
        book_close();open_text(paragraphs);
        book_style_t saved=book_style();
        assert(saved.size==size && saved.space==gap && saved.margin==margin);
        assert(book_has_mark() && book_page()==page && book_total()==total);
    }
    book_close();
    puts("PASS 81 persistent layouts with progress and bookmark");
    puts("PASS book: UTF-8, BOM, CRLF, line widths, resize, CRC, bookmarks, hot removal, 2 MiB");
    return 0;
}
