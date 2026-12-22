/* Check exact NDEF bytes in both directions. All examples are synthetic. */
#include "tag.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint32_t nfc_field_epoch(void){assert(0);return 0;}
bool tag_read_bytes(unsigned r,uint8_t *d,unsigned n)
{(void)r;(void)d;(void)n;assert(0);return false;}
bool tag_write_page(unsigned r,const uint8_t *d,uint32_t epoch)
{(void)epoch;(void)r;(void)d;assert(0);return false;}
static unsigned next(void){int c=getchar();assert(c>=0);return (unsigned)c;}
static unsigned word(void){unsigned n=next();return (n<<8)+next();}
int main(void)
{
    unsigned total=0,roundtrips=0;
    int kind;
    while((kind=getchar())!=EOF){
        unsigned tf=next(),bytes=word(),wire=word();
        assert(bytes<=840 && wire+5<=TAG_READ_MAX);
        char expected[841]={0};
        uint8_t buf[TAG_READ_MAX]={3};
        unsigned d=wire<255?2:4;
        if(d==4){buf[1]=255;buf[2]=(uint8_t)(wire>>8);buf[3]=(uint8_t)wire;}
        else buf[1]=(uint8_t)wire;
        assert(fread(expected,1,bytes,stdin)==bytes);
        assert(fread(buf+d,1,wire,stdin)==wire);
        buf[d+wire]=0xfe;
        tag_record_t r={0};
        assert(tag_decode(&r,buf,sizeof buf) && r.bytes==wire);
        assert((kind==1?r.kind==TAG_TEXT:r.kind==TAG_URI) && !strcmp(r.value,expected));
        if(tf){
            uint8_t encoded[TAG_WRITE_MAX];
            assert(tag_encode(encoded,r.kind,expected)&&!memcmp(buf,encoded,sizeof encoded));
            roundtrips++;
        }
        total++;
    }
    assert(total==87 && roundtrips>=80);
    printf("PASS Android to firmware: %u NDEF messages, %u exact bidirectional short records\n",total,roundtrips);
}
