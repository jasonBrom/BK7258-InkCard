#include "tag.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
static uint8_t memory[1024],before[1024];
static unsigned epoch,writes,fail_at,edge_at,foreign,reads;
static bool error_after_program;
uint32_t nfc_field_epoch(void){return epoch;}
bool tag_read_bytes(unsigned r,uint8_t *out,unsigned len)
{
    assert(len<=16 && len>0 && r+len<=1024);++reads;
    assert(r<888 || (r==0x390 && len==4) || (r==0x3bf && len==1));
    memcpy(out,memory+r,len);return true;
}
bool tag_write_page(unsigned r,const uint8_t *data,uint32_t expected)
{
    assert(expected==epoch);
    assert(r>=16 && r<64 && r%4==0);
    assert(r==16 || (memory[16]==3 && !memory[17] && memory[18]==254));
    ++writes;
    if(edge_at==writes){++epoch;return false;}
    if(foreign==writes){memory[50]^=0xAB;return false;}
    if(!error_after_program && fail_at==writes)return false;
    memcpy(memory+r,data,4);
    return fail_at!=writes;
}
static void setup(void)
{
    uint8_t head[]={0x1d,1,2,3,4,5,6,7,8,9,0,0,0xe1,16,0x6d,0};
    memset(memory,0,sizeof memory);memcpy(memory,head,sizeof head);
    memory[0x393]=255;
    assert(tag_encode(memory+16,TAG_URI,"https://example.com/#InkCard-BK7258"));
    memcpy(before,memory,sizeof memory);
    writes=fail_at=edge_at=foreign=0;error_after_program=false;
}
static void outside(void)
{
    assert(!memcmp(before,memory,16));
    assert(!memcmp(before+64,memory+64,sizeof memory-64));
}
int main(void)
{
    setup();
    assert(tag_header_check()==31 && reads==3 && !writes && !memcmp(memory,before,sizeof memory));
    memory[10]=1;assert(tag_header_check()==15);setup();
    memory[12]=0;assert(tag_header_check()==13);setup();
    tag_record_t x={0};uint8_t p[TAG_WRITE_MAX],empty[TAG_WRITE_MAX];
    assert(tag_read(&x)&&x.writable&&x.kind==TAG_URI&&!strcmp(x.value,"https://example.com/#InkCard-BK7258"));
    assert(tag_encode(p,TAG_URI,x.value)&&tag_commit(&x,p)==TAG_SAME&&!writes);
    assert(tag_encode(p,TAG_TEXT,"山岚 23.6°C   51% RH  IAQ 79"));
    assert(tag_commit(&x,p)==TAG_OK);unsigned steps=writes;
    assert(steps>5 && steps<=13);outside();
    assert(tag_read(&x)&&x.writable&&x.kind==TAG_TEXT&&!strcmp(x.value,"山岚 23.6°C   51% RH  IAQ 79"));
    assert(tag_encode(empty,TAG_BLANK,"")&&tag_commit(&x,empty)==TAG_OK);outside();
    assert(tag_read(&x)&&x.kind==TAG_BLANK&&x.writable);
    for(unsigned fault=1;fault<=steps;fault++){
        setup();assert(tag_read(&x));fail_at=fault;
        assert(tag_commit(&x,p)==TAG_RESTORED);
        assert(!memcmp(memory,before,sizeof memory));outside();
        setup();assert(tag_read(&x));fail_at=fault;error_after_program=true;
        unsigned rc=tag_commit(&x,p);
        assert((rc==TAG_RESTORED && !memcmp(memory,before,sizeof memory)) ||
               (rc==TAG_OK && !memcmp(memory+16,p,TAG_WRITE_MAX)));
        outside();
        setup();assert(tag_read(&x));edge_at=fault;
        assert(tag_commit(&x,p)==TAG_UNCERTAIN&&writes==fault);outside();
    }
    setup();assert(tag_read(&x));foreign=2;
    assert(tag_commit(&x,p)==TAG_UNCERTAIN && writes==2);outside();
    setup();assert(tag_read(&x));++epoch;assert(tag_commit(&x,p)==TAG_CHANGED&&!writes);outside();
    setup();assert(tag_read(&x));memory[21]='T';assert(tag_commit(&x,p)==TAG_CHANGED&&!writes);
    for(unsigned i=0;i<7;i++){
        unsigned reg[]={10,11,15,0x390,0x391,0x3bf,63};
        setup();memory[reg[i]]^=1;assert(tag_read(&x)&&!x.writable);
        assert(tag_commit(&x,p)==TAG_LOCKED&&!writes);
    }
    setup();memory[12]=0;assert(!tag_read(&x));
    char v[64];memset(v,'a',sizeof v);v[TAG_TEXT_MAX]=0;
    assert(tag_encode(p,TAG_TEXT,v)&&p[47]==254);
    v[TAG_TEXT_MAX]='b';v[TAG_TEXT_MAX+1]=0;assert(!tag_encode(p,TAG_TEXT,v));
    memset(v,'a',sizeof v);memcpy(v,"https://x/",10);v[TAG_URL_MAX]=0;
    assert(tag_encode(p,TAG_URI,v)&&p[47]==254);
    v[TAG_URL_MAX]='z';v[TAG_URL_MAX+1]=0;assert(!tag_encode(p,TAG_URI,v));
    assert(!tag_encode(p,TAG_TEXT,"bad\nline") && !tag_encode(p,TAG_TEXT,"abc\xed\xa0\x80") &&
           !tag_encode(p,TAG_TEXT,"⛰\xef\xb8\x8f\xff") && !tag_encode(p,TAG_TEXT,"\xef\xbb\xbf"));
    assert(!tag_encode(p,TAG_TEXT,"a\xc2\xad" "b") && !tag_encode(p,TAG_TEXT,"a\xe2\x80\xa8" "b"));
    assert(!tag_encode(p,TAG_TEXT,"\xe2\x81\xa0") && !tag_encode(p,TAG_TEXT,"\xd8\x9c"));
    assert(!tag_encode(p,TAG_TEXT,"\xef\xbf\xb9") && !tag_encode(p,TAG_TEXT,"\xe1\xa0\x8e"));
    assert(!tag_encode(p,TAG_URI,"http://test")&&!tag_encode(p,TAG_URI,"https://user@host")&&
           !tag_encode(p,TAG_URI,"https://")&&!tag_encode(p,TAG_URI,"https://a\nb")&&
           !tag_encode(p,TAG_URI,"https://a\\bad"));
    assert(!tag_encode(p,TAG_URI,"https://a..b/") && !tag_encode(p,TAG_URI,"https://a.-b/") &&
           !tag_encode(p,TAG_URI,"inkcard://connect?x") && !tag_encode(p,TAG_URI,"inkcard://control"));
    setup();assert(tag_read(&x)&&tag_encode(p,TAG_URI,TAG_CONNECT));
    assert(tag_commit(&x,p)==TAG_OK && tag_read(&x) && x.writable && x.kind==TAG_URI && !strcmp(x.value,TAG_CONNECT));
    assert(memory[22]==0);outside();
    uint8_t utf16[]={3,13,0xd1,1,9,'T',0x82,'z','h',0xff,0xfe,0x71,0x5c,0x9a,0x5c,0xfe};
    assert(tag_decode(&x,utf16,sizeof utf16) && !strcmp(x.value,"山岚") && !x.writable);
    memcpy(utf16+9,"\x5c\x71\xd8\x40\xdc\x00",6);
    assert(tag_decode(&x,utf16,sizeof utf16) && !strcmp(x.value,"山𠀀"));
    utf16[11]=0xdc;assert(!tag_decode(&x,utf16,sizeof utf16)&&!*x.value);
    utf16[11]=0xd8;utf16[13]=0;assert(!tag_decode(&x,utf16,sizeof utf16)&&!*x.value);
    utf16[6]=0x83;assert(!tag_decode(&x,utf16,sizeof utf16));
    memcpy(utf16+9,"\xef\xbb\xbf\xe5\xb1\xb1",6);utf16[6]=2;
    assert(tag_decode(&x,utf16,sizeof utf16) && !strcmp(x.value,"山"));
    /* Extended length and long NDEF header from a phone are read only. */
    setup();uint8_t *d=memory+16;
    static const uint8_t ext[]={3,255,1,54,193,1,0,0,1,47,'T',2,'z','h'};
    memcpy(d,ext,sizeof ext);memset(d+sizeof ext,'X',300);d[314]=254;
    unsigned initial=reads;
    assert(tag_read(&x)&&x.kind==TAG_TEXT&&!x.writable&&strlen(x.value)==300);
    assert(reads-initial==24); /* 6 snapshot + ceil((315-48)/16) + reread header */
    assert(x.records==1 && tag_pages(&x)==1);
    assert(tag_text_pages(x.value)==1);
    d[3]=55;assert(tag_read(&x)&&x.kind==TAG_UNKNOWN&&!x.writable);
    for(unsigned n=0;n<=314;n++){
        tag_record_t record={0};
        assert(!tag_decode(&record,d,n));
    }
    uint8_t legacy[]={3,255,3,100,193,1,0,0,3,93,'T',130,'z','h'};
    memcpy(d,legacy,sizeof legacy);
    for(unsigned j=14;j<872;j+=2){d[j]=0x5c;d[j+1]=0x71;}
    assert(tag_read(&x)&&x.kind==TAG_TEXT&&!x.writable&&strlen(x.value)==1287);
    assert(tag_text_pages(x.value)==3);
    puts("PASS local companion URI, UTF-8 + UTF-16 BE / LE, BOM, surrogate validation, 872-byte tag");
    setup();d=memory+16;
    uint8_t pair[]={3,20,0x99,1,4,2,'T','i','d',2,'z','h','A',
                    0x51,1,5,'U',2,'x','.','c','n',254};
    memset(d,0,48);memcpy(d,pair,sizeof pair);
    assert(tag_read(&x)&&x.kind==TAG_BUNDLE&&x.records==2&&!x.writable);
    assert(tag_pages(&x)==2 && !strcmp(x.value,"A"));
    unsigned page=1,idx=tag_item_at(&x,&page);
    assert(!page&&idx==1 && !strcmp(x.value+x.item[idx].offset,"https://www.x.cn"));
    assert(tag_commit(&x,p)==TAG_LOCKED&&!writes);
    for(unsigned i=0;i<sizeof pair-1;i++)assert(!tag_decode(&x,pair,i));
    static const uint8_t invalid[]={0x19,0x39,0x99,0xb9,0xd9,0x9a};
    for(unsigned i=0;i<sizeof invalid;i++){
        memcpy(d,pair,sizeof pair);if(i==2)d[13]=invalid[i];else d[2]=invalid[i];
        assert(!tag_decode(&x,d,sizeof pair) && !*x.value && !x.writable && !x.records);
    }
    memcpy(d,pair,sizeof pair);d[13]=0x11;assert(!tag_decode(&x,d,sizeof pair)&&!x.records);
    memcpy(d,pair,sizeof pair);d[16]='X';assert(!tag_decode(&x,d,sizeof pair)&&!*x.value);
    memcpy(d,pair,sizeof pair);d[5]=43;assert(!tag_decode(&x,d,sizeof pair));
    for(unsigned count=1;count<=17;count++){
        d[0]=3;d[1]=count*6;
        for(unsigned j=0;j<count;j++){
            unsigned at=2+j*6;
            uint8_t head[]={17,1,2,'U',2,'X'};head[0]|=(j?0:128)|(j+1==count?64:0);
            memcpy(d+at,head,sizeof head);
        }
        d[2+count*6]=254;
        assert(tag_read(&x));assert(!x.writable);
        assert(x.records==(count<=16?count:0));
        if(count<=16)assert(tag_pages(&x)==count);
    }
    setup();d=memory+16;
    uint8_t prefixed[64]={0,1,3,160,12,52,0};
    memcpy(prefixed+7,memory+16,48);memcpy(d,prefixed,64);
    initial=reads;assert(tag_read(&x)&&x.kind==TAG_URI&&!x.writable && reads-initial==6);
    /* Boundary-crossing length and control TLVs. No access before or
     * beyond the public capacity even for malformed messages. */
    for(unsigned n=0;n<872;n++){
        memset(d,0,872);unsigned len=872-n;
        memcpy(d+n,pair,len<sizeof pair?len:sizeof pair);
        assert(tag_read(&x));
        assert(!x.writable);
        assert(x.records==(len>=sizeof pair-1?2u:0u));
    }
    puts("PASS read-only multi-record messages, ID skip, full-message validation, 872 offsets, bounded I2C reads");
    char normalized[TAG_LINE_BYTES];
    const char *label="Lu\xcc\x88\xcc\x8c" "e\xcc\x81";
    assert(tag_line(&label,normalized)&&!strcmp(normalized,"Lǚé")&&!*label);
    unsigned seed=1;
    for(unsigned tries=0;tries<12000;tries++){
        unsigned len=(tries*67u)%873;
        for(unsigned i=0;i<len;i++){seed=seed*1664525u+1013904223u;d[i]=(uint8_t)(seed>>24);}
        if(len>8 && tries%2==0){d[0]=3;d[1]=(uint8_t)(len-3);d[2]=209;d[3]=1;d[4]=(uint8_t)(len-7);d[5]='T';}
        tag_record_t record={0};
        if(tag_decode(&record,d,len)){
            assert(record.kind && strlen(record.value)<sizeof record.value);
            assert(tag_text_pages(record.value)<=89);
        }
    }
    printf("PASS NDEF Type 2, %u failure points x3, RF race, no lock/config writes, long records, 12000 bounded parser cases, %u test reads\n",steps,reads);
}
