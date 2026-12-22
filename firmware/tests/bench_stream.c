/* Link this driver with a full release's transcript fixture and cJSON.
 * This is a Linux host CPU test, not a network or display benchmark. */
#include <time.h>
#define main transcript_checks
#include <test_transcript.c>
#undef main
static uint64_t tick_ns(void)
{
    struct timespec t;
    assert(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t)==0);
    return (uint64_t)t.tv_sec*1000000000u+(unsigned)t.tv_nsec;
}
static int cmp(const void *a,const void *b){
    uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;
    return x<y?-1:x>y;
}
int main(void)
{
    static reply_text_t output,stt,expected;
    story=&output;heard=&stt;
    static const char *part[]={"今天","气温","十","八","度","，","晴","。"};
    for(unsigned i=0;i<2000;++i)reply_append(&expected,part[i%8]);
    assert(!expected.clipped);
    printf("{\"bytes\":%u,\"deltas\":2000,\"trials\":9,\"median_cpu_ns\":[",(unsigned)sizeof(xstream_t));
    for(unsigned mode=0;mode<3;mode++){
        uint64_t runs[9];
        for(unsigned n=0;n<10;n++){
            xstream_t *s=psram_zalloc(sizeof *s);assert(s);reset();
            uint64_t start=tick_ns();
            if(mode==1)xstage_content(s,false,"<think>private</think>",true,false);
            if(mode==2)xstage_content(s,false,"<tool_call>{\"name\":\"weather\"}</tool_call>",true,false);
            for(unsigned i=0;i<2000;i++)xstage_content(s,false,part[i%8],true,false);
            uint64_t end=tick_ns();
            assert(!memcmp(story,&expected,sizeof expected));
            if(n)runs[n-1]=end-start;
            xwipe(s,sizeof *s);
        }
        qsort(runs,9,sizeof *runs,cmp);
        printf("%s%llu",mode?",":"",(unsigned long long)runs[4]);
    }
    puts("]}");
    return 0;
}
