"""Run the release C pairing implementation against LinkTest on synthetic data.
stdin and stdout belong to the disposable Java test. No physical radio or files
with connection settings. Use the project's SDK_DIR or the default build tree.
"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[2]
src=root/'firmware/project/ap'
lib=(Path(os.getenv('SDK_DIR','/opt/pcb1-sdk'))/'ap/components/psa_mbedtls/mbedtls').resolve()
units='aes bignum bignum_core bignum_mod bignum_mod_raw cipher cipher_wrap constant_time ecdh ecp ecp_curves ecp_curves_new gcm platform_util sha256'.split()
opts='AES_C BIGNUM_C CIPHER_C ECDH_C ECP_C ECP_DP_SECP256R1_ENABLED GCM_C SHA256_C'.split()
flags=['gcc','-pipe','-O2','-Iinclude','-Ilibrary','-I'+str(src),'-DMBEDTLS_CONFIG_FILE="/dev/null"']+['-DMBEDTLS_'+x for x in opts]
stub="""
#include <sys/random.h>
static int bk_trng_driver_init(void){return 0;}
static int bk_fill_rand(void *p,size_t n){return getrandom(p,n,0)==n?0:-1;}
"""
code=(src/'net_protocol.c').read_text(encoding='utf8').replace('#include <driver/trng.h>',stub)
code+=r'''
#include <assert.h>
#include <stdio.h>
static void message(ink_packet_t *p,int type){
    memset(p,0,sizeof *p);
    do{
        unsigned char part[20];
#ifdef TEST_TTY
        char line[128];
        do{assert(fgets(line,sizeof line,stdin));}while(line[0]!='@');
        int length=(strcspn(line,"\r\n")-1)/2;
        assert(length>=4&&length<=20);
        for(int i=0;i<length;i++)assert(sscanf(line+1+2*i,"%2hhx",&part[i])==1);
#else
        int length=getchar();
        assert(length>=4&&length<=20);
        assert(fread(part,1,length,stdin)==(size_t)length);
#endif
        assert(ink_append(p,part,length)&&p->instruction==type);
    }while(p->used<p->size);
}
int main(void){
    const char *name[]={"x","山岚-样机","01234567890123456789012345678901"};
    const char *word[]={"00000000","测试数据123!","012345678901234567890123456789012345678901234567890123456789012"};
    setvbuf(stdout,NULL,_IONBF,0);
    for(unsigned i=0;i<12;i++){
        ink_packet_t p;ink_session_t paired;ink_wifi_t wifi;
        message(&p,1);
        assert(ink_exchange(p.bytes,&paired));
#ifdef TEST_TTY
        for(int k=0;k<NET_POINT;k++)printf("%02X",paired.point[k]);
        printf("%06u\n",paired.code);
#else
        assert(fwrite(paired.point,1,NET_POINT,stdout)==NET_POINT);
        printf("%06u",paired.code);
#endif
        message(&p,2);
        assert(ink_decrypt(paired.key,&p,&wifi));
        assert(!strcmp(name[i%3],wifi.ssid)&&!strcmp(word[i%3],wifi.pass));
        ink_wipe(&p,sizeof p);ink_wipe(&wifi,sizeof wifi);ink_wipe(&paired,sizeof paired);
#ifdef TEST_TTY
        puts("OK");
#else
        putchar(1);
#endif
    }
}
'''
if '--tty' in sys.argv: flags.append('-DTEST_TTY=1')
with tempfile.TemporaryDirectory() as tmp:
    file=Path(tmp)/'radio'
    subprocess.run([*flags,*(f'library/{item}.c' for item in units),'-x','c','-','-o',str(file)],
                   cwd=lib,input=code.encode(),check=True)
    sys.exit(subprocess.run([str(file)]).returncode)
