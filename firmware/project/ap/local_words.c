/* Wanson defines the graph and word table in its header. Include once. */
#include "local_words.h"
#include <os/os.h>
#include <modules/pm.h>
#include <string.h>
#include "asr.h"

/* SDK requires 480 signed mono samples. Its score field is unused.
 * Only an exact match may open a conversation. Other commands do nothing. */
bool wake_model_open(void){
    if(Wanson_ASR_Init()!=0)return false;
    Wanson_ASR_Reset();
    return true;
}
int wake_model_feed(int16_t *frame){
    const char *text=NULL;
    float ignored=0;
    int rc=Wanson_ASR_Recog(frame,480,&text,&ignored);
    if(rc<0)return -1;
    if(rc!=1)return 0;
    bool match=text&&!strcmp(text,"小智小智");
    Wanson_ASR_Reset();
    return match?1:2;
}
void wake_model_close(void){Wanson_ASR_Release();}

static bool known(const char *word)
{
    /* Exclude decoder tokens and final #0. Never dispatch recognized commands. */
    for (size_t i=4; i+1<sizeof(fst_words)/sizeof(*fst_words); ++i)
        if (word && !strcmp(word, fst_words[i])) return true;
    return false;
}

int local_words(const int16_t *pcm, size_t samples, char *out, size_t cap, bool (*stop)(void))
{
    enum { BLOCK=480, LEAD=8, TAIL=24 };
    if (!pcm || !out || !cap || samples>16000*20) return -1;
    out[0]=0;
    int rc=-1;
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_480M);
    if (Wanson_ASR_Init()!=0) goto done;
    Wanson_ASR_Reset();
    rc=0;
    for (size_t i=0; i<LEAD+(samples+BLOCK-1)/BLOCK+TAIL; i++) {
        if (stop && stop()) break;
        short frame[BLOCK] __attribute__((aligned(4)))={0};
        if (i>=LEAD) {
            size_t pos=(i-LEAD)*BLOCK;
            if (pos<samples) memcpy(frame,pcm+pos,2*(samples-pos<BLOCK ? samples-pos : BLOCK));
        }
        const char *word=NULL;
        float score=0;
        int r=Wanson_ASR_Recog(frame,BLOCK,&word,&score);
        if (r<0) { rc=-1; break; }
        if (r==1 && known(word) && strlen(word)<cap) {
            strcpy(out,word);
            rc=1;
            break;
        }
        if ((i&15)==15) rtos_delay_milliseconds(1);
    }
    Wanson_ASR_Release();
done:
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_DEFAULT);
    return rc;
}
