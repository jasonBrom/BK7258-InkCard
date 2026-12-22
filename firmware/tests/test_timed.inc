#include <stdlib.h>
static unsigned version354;
static unsigned fault354,position354,size354,published354;
static timed_result_t result354;
static char file354[T_RAW];
void air_usb_metadata(timed_meta_t *m){
    *m=(timed_meta_t){.board=1,.sensor=2,.raw_version=version354,.nonce=0x12345678,.role=1,.iso="2026-12-20T08:00:00.000Z",
        .names={"未标记","香薰","标记二","标记三"}};
}
void air_usb_stored(const timed_result_t *m){result354=*m;}
void *psram_malloc(size_t n){return fault354==2?NULL:malloc(n);}
void psram_free(void *p){free(p);}
bool card_start(void){return fault354!=3;}
bool card_sync(void){return true;}
void card_stop(void){}
FRESULT f_mount(FATFS *p,const char *s,int n){(void)s;(void)n;return !p && fault354==10?FR_DISK_ERR:FR_OK;}
FRESULT f_mkdir(const char *s){return strlen(s)<15?(fault354==4?FR_DISK_ERR:FR_EXIST):fault354==5?FR_EXIST:FR_OK;}
FRESULT f_open(FIL *f,const char *s,int flags){
    (void)f;(void)s;position354=0;
    if(flags!=FA_READ){assert(flags==(FA_CREATE_NEW|FA_WRITE));size354=0;}
    return FR_OK;
}
FRESULT f_close(FIL *f){(void)f;return FR_OK;}
FRESULT f_sync(FIL *f){(void)f;return FR_OK;}
FSIZE_t mock_size(void){return size354;}
FRESULT f_read(FIL *f,void *p,UINT n,UINT *got){
    (void)f;assert(position354+n<=size354);memcpy(p,file354+position354,n);*got=n;position354+=n;
    if(fault354==7 || (fault354==9 && published354))((char*)p)[0]^=1;
    return FR_OK;
}
FRESULT f_write(FIL *f,const void *p,UINT n,UINT *got){
    (void)f;assert(n<=256 && size354+n<sizeof file354);memcpy(file354+size354,p,n);size354+=n;*got=n-(fault354==6);
    return FR_OK;
}
FRESULT f_rename(const char *a,const char *b){
    assert(strstr(a,".TMP") && strstr(b,"1:/LABTRAIN/12345678/2026_12_20_08_00_Board_1_PowerOnOff_1_0000000112345678_File_1."));
    assert(strstr(b,published354?".bmerawdata":".bmelabelinfo"));published354++;
    return fault354==8?FR_DISK_ERR:FR_OK;
}
static void test_timed(void){
    for(version354=12;version354<=13;version354++)
    for(fault354=1;fault354<=10;fault354++){
        published354=0;
        timed_begin();
        for(unsigned k=1;k<=166;k++){
            hp_wire_t wire={0};uint32_t ms=1000+(k-1)*10780;
            const unsigned dt[]={5,2,10,30,5,5,5,5,5,5};
            for(unsigned i=0;i<10;i++){
                uint8_t *p=wire.rows[i];ms+=140*dt[i];
                uint32_t ohm=110000+k*10+i,pa=101205;
                int16_t temp=-50;uint16_t rh=5200;
                memcpy(p,&k,2);memcpy(p+2,&ms,4);memcpy(p+6,&temp,2);memcpy(p+8,&rh,2);
                memcpy(p+10,&pa,3);memcpy(p+13,&ohm,4);p[17]=i;p[18]=(ms-1000)/140;p[19]=1;
            }
            wire.crc=badge_crc32(wire.rows,T_WIRE);timed_append(&wire);
        }
        timed_end(&(inference_t){.complete=166,.state=AI_CAPTURED,.capture_ms=1800000});
        assert(result354.status==fault354);
        if(fault354==1){
            assert(published354==2);
            printf("PASS T1 166 cycles, nine TF faults. version=%u CRC %u %u %u %u\n",version354,result354.raw_size,result354.raw_crc,result354.label_size,result354.label_crc);
        }
    }
}
