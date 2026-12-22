/* Same text and renderer. The file service is memcpy from local memory.
 * Measures parse/index CPU only, without SD, clocks or screen timings. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include <book.c>
static char filebuf[MAX_FILE+1];
static int length;
static uint32_t digest;
uint32_t card_change_count(void){return 1;}
void storage_read_begin(void){}
void storage_read_end(void){}
int storage_size(const char *name){return !strcmp(name,"BOOK.TXT")?length:-1;}
bool storage_read(const char *name,void *out,unsigned n)
{
    assert(!strcmp(name,"BOOK.TXT") && n==(unsigned)length);
    memcpy(out,filebuf,n);
    return true;
}
bool storage_write(const char *name,const void *src,unsigned n)
{(void)name;(void)src;(void)n;return false;}
static uint64_t nanos(void)
{
    struct timespec a;
    int err=clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&a);assert(!err);
    return (uint64_t)a.tv_sec*1000000000u+a.tv_nsec;
}
static unsigned index_rows(void)
{
    assert(book_external() && book_total() && !book_error());
    digest=digest*1664525u + badge_crc32(reader.pages,book_total()*4);
    return book_total();
}
static void run(int kind,int trial)
{
    uint64_t begin=nanos();
    book_open();
    uint64_t first=nanos();
    digest=0;
    unsigned s=index_rows(),cap;
#ifdef PREVIOUS_PAGING
    cap=(length/BIG_ROWS+1)*4u;
#else
    cap=reader.capacity*4u+(reader.headings?BOOK_HEADINGS*4u:0u);
#endif
    assert(cap>=4u*s);
    uint64_t t=nanos();
    reader.pos.large=1;paginate();
    uint64_t second=nanos();
    unsigned l=index_rows();
    assert(cap>=4u*l);
    printf("%d %d %d %u %u %u %u %llu %llu\n",kind,trial,length,s,l,cap,digest,
        (unsigned long long)(first-begin),(unsigned long long)(second-t));
    book_close();
}
int main(void)
{
    static const char *const input[]={
        "山路忽然变得开阔。远处的房屋零星地点缀在山腰，松针在脚底发出轻响。捡起一颗松果，听了片刻松涛，便转身向湖畔走去。\n",
        "山水天地山丘云海山林风光松溪叶雨",
        "Paper, light and a small boat. A walk by the lake.\r\n",
        "\t\t\t\t(abcdef)\t\t\t\t1234567890\t\t\t\t\t\t",
        "## 雨季\n清晨的山路\n# 阳光\n\n",
        "a️\U000E0100\t𠮷野家\u2028\u200d❄️\t。\r山路\n\n",
        "\n"
    };
    for(unsigned i=0;i<sizeof input/sizeof *input;i++){
        unsigned n=(unsigned)strlen(input[i]);length=0;
        while(length+(int)n<=MAX_FILE){
            memcpy(filebuf+length,input[i],n);length+=(int)n;
        }
        filebuf[length-1]=i==6?'Z':filebuf[length-1];
        for(int k=0;k<3;k++)run((int)i,k);
    }
    return 0;
}
