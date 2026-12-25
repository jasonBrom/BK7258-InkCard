#pragma once
/* Exercise the production controller/renderers with deterministic peripheral fixtures. */
#include "ui.h"
#include "nose.h"
#include "book.h"
#include "voice.h"
#include "connectivity.h"
#include "storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int radio,voice,smell,confirms;
static bool wifi;
static int forgot;
void net_forget(void){forgot=2;wifi=false;}
int net_forget_state(void){return forgot;}
bool net_mac(uint8_t mac[6]){memset(mac,17,6);return true;}
static unsigned code;
void net_confirm(unsigned c){if(c==code){confirms++;radio=NET_LINKED;}}
void net_cancel(void){radio=NET_OFFLINE;}
void net_pair(void){radio=NET_PAIRING;}
bool net_pair_active(void){return radio!=NET_OFFLINE;}
int net_state(void){return radio;}
unsigned net_code(void){return code;}
bool net_online(void){return wifi;}
bool net_app_linked(void){return radio==NET_LINKED;}
static unsigned test_options;
static bool test_options_error;
static bool test_speaker=true;
unsigned voice_options(void){return test_options;}
bool voice_options_fault(void){return test_options_error;}
bool voice_options_save(unsigned flags){
    test_options=test_options_error?ASSIST_RESTRICTED:flags;
    test_speaker=!(test_options&ASSIST_MUTE);
    return !test_options_error;
}
bool voice_speaker_enabled(void){return test_speaker;}
void voice_toggle_speaker(void){test_speaker=!test_speaker;}
int voice_state(void){return voice;}
static reply_text_t fixture;
static reply_text_t question;
static unsigned fixture_progress;
static uint32_t fixture_revision;
static voice_environment_t offered;
static voice_receipt_t sent_receipt;
static voice_turn_t fixture_turn;
voice_turn_t voice_turn_info(void){return fixture_turn;}
bool voice_receipt(voice_receipt_t *out){*out=sent_receipt;return out->valid;}
unsigned voice_progress(void){return fixture_progress;}
uint32_t voice_revision(void){return fixture_revision;}
void voice_offer_environment(const voice_environment_t *v){offered=v?*v:(voice_environment_t){0};}
unsigned voice_heard_rows(void){return question.lines;}
void voice_heard_line(unsigned index,char*out,size_t size){
    snprintf(out,size,"%s",index<question.lines?question.row[index]:"");
}
unsigned voice_pages(void){return reply_combined_pages(question.lines,(voice==VOICE_THINKING || voice==VOICE_PLAYING || ((voice==VOICE_DONE || voice==VOICE_FOLLOW || voice==VOICE_ERROR) && (question.lines || sent_receipt.valid))) && !fixture.lines?1:fixture.lines);}
bool voice_text_line(unsigned i,char *out,size_t size){
    snprintf(out,size,"%s",i<fixture.lines?fixture.row[i]:"");
    return fixture.clipped;
}
void voice_stop(void){voice=VOICE_IDLE;}
void voice_toggle(void){voice=VOICE_LISTENING;}
static bool used_pc;
void voice_local(bool computer){used_pc=computer;voice=VOICE_LISTENING;}
void voice_answer(char *out,size_t n){
    if(!out||!n)return;
    const char *a=voice==VOICE_BIND?"000000":"你好，当前房间的相对湿度为 51%。这段文字仅用于字符检查。";
    size_t len=strlen(a);
    if(len>=n){
        len=n-1;
        while(len && ((unsigned char)a[len]&0xc0u)==0x80u)len--;
    }
    memcpy(out,a,len);out[len]=0;
}
bool voice_configure(const char *ip,uint16_t p,const char *key){return ip&&p==7258&&strlen(key)==64;}
int nose_state(void){return smell;}
void nose_cancel(void){if(smell==NOSE_RUNNING)smell=NOSE_CANCELLED;}
void nose_init(void){smell=NOSE_IDLE;}
int nose_count(int label){return label+3;}
int nose_result(void){return 1;}
uint32_t nose_ohms(unsigned i){const unsigned r[]={38000,115000,129000,74000};return r[i];}
bool nose_start(int label){(void)label;smell=NOSE_RUNNING;return true;}
static unsigned imu_starts,imu_stops,imu_steps;
static bool imu_offline,imu_moving;
bool imu_stream_begin(void){imu_starts++;return !imu_offline;}
bool imu_stream_end(void){imu_stops++;return true;}
int imu_stream_next(int16_t a[6]){imu_steps++;memset(a,0,12);a[2]=4096;if(imu_moving)a[4]=380;return imu_offline?-1:1;}
bool imu_read(int16_t out[6]){for(int i=0;i<6;i++)out[i]=-230+i;return true;}
static uint8_t nfc_memory[0x3c0]={[10]=0,[11]=0,[12]=0xe1,[13]=16,[14]=0x6d,[16]=3,[18]=0xfe,[0x393]=255};
static unsigned nfc_writes,nfc_epoch;
uint32_t nfc_field_epoch(void){return nfc_epoch;}
bool tag_read_bytes(unsigned reg,uint8_t *dst,unsigned n){assert(reg+n<=sizeof nfc_memory);memcpy(dst,nfc_memory+reg,n);return true;}
bool tag_write_page(unsigned reg,const uint8_t*src,uint32_t expected){if(expected!=nfc_epoch)return false;assert(reg>=16 && reg<64 && reg%4==0);memcpy(nfc_memory+reg,src,4);++nfc_writes;return true;}
bool nfc_uid(uint8_t uid[7]){memset(uid,5,7);return true;}
static uint32_t fixture_epoch;
uint32_t card_change_count(void){return fixture_epoch;}
static bool fixture_tf_timeout;
bool card_no_reply(void){return fixture_tf_timeout;}
void storage_read_begin(void){}
void storage_read_end(void){}
static const char *nfc_text,*book_text;
static const uint8_t *test_cover;
static unsigned test_cover_len;
static const uint8_t *game_test_blob,*summit_test_blob;
int storage_head(const char *name,void *dst,unsigned cap){
    if(fixture_tf_timeout)return -2;
    if(game_test_blob && !strcmp(name,"G00.IGP") && cap>=IGP_BYTES){
        memcpy(dst,game_test_blob,IGP_BYTES);return IGP_BYTES;
    }
    if(summit_test_blob && !strcmp(name,"G01.IGP") && cap>=IGP_BYTES){
        memcpy(dst,summit_test_blob,IGP_BYTES);return IGP_BYTES;
    }
    if(!book_text || strcmp(name,"BOOK.TXT"))return -1;
    unsigned n=strlen(book_text);memcpy(dst,book_text,n<cap?n:cap);return (int)n;
}
static const uint8_t *fixture_photo;
#ifdef INK_WINDOW_SAVES
static uint8_t marks[2][32];
static unsigned sizes[2];
static int mark_slot(const char *name){
    return strlen(name)==12 && !memcmp(name+8,".IB",3) && (name[11]=='0'||name[11]=='1')?name[11]-'0':-1;
}
#endif
int storage_size(const char *name){
#ifdef INK_WINDOW_SAVES
    int i=mark_slot(name);if(i>=0)return sizes[i]?(int)sizes[i]:-1;
#endif
    if(fixture_tf_timeout)return -2;
    if(fixture_photo && !strcmp(name,"IMG001.BIN"))return PHOTO_PACKED;
    if(test_cover && !strcmp(name,"BOOK.ICV"))return (int)test_cover_len;
    if(book_text && !strcmp(name,"BOOK.TXT"))return (int)strlen(book_text);
    if(!strcmp(name,"NFC.TXT") && nfc_text)return (int)strlen(nfc_text);
    return -1;
}
bool storage_read(const char *file,void *dst,unsigned len){
#ifdef INK_WINDOW_SAVES
    int i=mark_slot(file);if(i>=0 && sizes[i]==len){memcpy(dst,marks[i],len);return true;}
#endif
    if(fixture_photo && !strcmp(file,"IMG001.BIN") && len==PHOTO_PACKED){memcpy(dst,fixture_photo,len);return true;}
    if(test_cover && !strcmp(file,"BOOK.ICV") && len==test_cover_len){memcpy(dst,test_cover,len);return true;}
    if(book_text && !strcmp(file,"BOOK.TXT") && strlen(book_text)==len){memcpy(dst,book_text,len);return true;}
    if(!strcmp(file,"NFC.TXT") && nfc_text && len==strlen(nfc_text)){memcpy(dst,nfc_text,len);return true;}
    return false;
}
bool storage_write(const char *file,const void *p,unsigned len){
#ifdef INK_WINDOW_SAVES
    int i=mark_slot(file);if(i>=0 && len==32){memcpy(marks[i],p,len);sizes[i]=len;return true;}
#endif
    (void)file;(void)p;(void)len;return false;
}
unsigned photo_index(uint8_t *ids,unsigned n){assert(n);ids[0]=1;return 1;}
bool photo_load(const char *file,uint8_t *p){(void)file;(void)p;return false;}


void music_init(void){}
void music_stop(void){}
void music_allow(bool allowed){(void)allowed;}
unsigned music_view(char *t,size_t cap,char *ip){(void)t;(void)cap;ip[0]=0;return 0;}

static bool running_hp;
bool inference_active(void){return running_hp;}
bool inference_start(inference_t *r,uint32_t t,bool tf){(void)t;(void)tf;r->state=AI_ACTIVE;running_hp=true;return true;}
void inference_stop(inference_t *r,unsigned state){running_hp=false;r->state=state;}
unsigned inference_step(inference_t *r,uint32_t t){(void)t;inference_stop(r,AI_NO_RESULT);return 0;}
static bool mock_monitor;
static unsigned pauses,resumes;
static env_report_t mock_report;
void monitor_pause(void){pauses++;}
void monitor_resume(void){resumes++;}
bool monitor_start(void){return mock_monitor;}
bool monitor_enabled(void){return mock_monitor;}
static air_trim_t fake_trim;
static reference_t mock_reference;
void monitor_reference(reference_t *out){*out=mock_reference;}
static unsigned trim_saves;
bool monitor_trims(air_trim_t *s){*s=fake_trim;return true;}
bool monitor_save_trims(const air_trim_t *s){fake_trim=*s;trim_saves++;return true;}
static unsigned test_air_queries;
bool monitor_get(env_report_t *out){test_air_queries++;*out=mock_report;return mock_report.serial!=0;}
static unsigned air_logs;
int storage_air2(const char *buf){
    const char *name="AIR2.CSV";unsigned n=(unsigned)strlen(buf);
    assert(!strcmp(name,"AIR2.CSV") && n>25 && n<160 && ((const char*)buf)[n-1]=='\n');
    (void)name;(void)n;air_logs++;return 0;
}

bool air_usb_demo(bool idle){(void)idle;return false;}
bool air_usb_poll(bool idle,const inference_t *hp){(void)idle;(void)hp;return false;}
void air_usb_setup(inference_t *q){(void)q;assert(0);}
bool air_usb_lease(void){assert(0);return false;}
void air_usb_record(const inference_t *hp,const hp_wire_t *v){(void)hp;(void)v;assert(0);}
bool inference_collect(inference_t *r,uint32_t ms){(void)r;(void)ms;assert(0);return false;}
const hp_wire_t *inference_record(void){assert(0);return NULL;}
