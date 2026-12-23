/* B5 uses a fresh paired session for one contiguous window. Traffic
 * never enters the firmware updater. Only authenticated bytes advance
 * the staging cursor; D6 is still required to publish the complete file. */
static bool file_reply(int fd,mbedtls_gcm_context *gcm,unsigned phase,unsigned error,unsigned offset)
{
    uint8_t msg[32]={'I','C','F','1',phase,error},out[48],iv[12]={'F',phase};
    if(phase==2)put32(iv+8,offset);
    put32(msg+8,offset);
    return !mbedtls_gcm_crypt_and_tag(gcm,MBEDTLS_GCM_ENCRYPT,sizeof msg,iv,sizeof iv,
        NULL,0,msg,out,16,out+sizeof msg) && music_io(fd,out,sizeof out,true);
}
static void file_window(int fd,mbedtls_gcm_context *gcm,const uint8_t *q,unsigned peer)
{
    unsigned base=up_le(q+4),n=up_le(q+16);
    unsigned error=n<=CONTROL_WINDOW?control_push(q,peer,NULL,n):C_RANGE;
    uint8_t *wire=error?NULL:psram_malloc(2*UP_STEP+16);
    if(!error && !wire)error=C_MEMORY;
    if(!error && fd==-2 && !net_lab_image_begin(wire,n))error=C_BUSY;
    if(!file_reply(fd,gcm,0,error,base) || error)goto done;
    /* The USB console accepts exactly 208 bytes per command. Keep
     * its record width and acknowledge each frame for flow control. */
    unsigned step=fd==-1?192u:UP_STEP;
    for(unsigned i=0;i<n;i+=step){
        unsigned size=n-i<step?n-i:step;
        unsigned encoded=fd==-1?step:size;
        uint8_t iv[12]={'B'},row[16];
        memcpy(row,q,16);
        put32(iv+8,base+i);
        for(unsigned k=0;k<4;k++)row[k+4]=(uint8_t)((base+i)>>(k*8));
        if(fd==-2?!net_lab_image_wait(i):!music_io(fd,wire,encoded+16,false))goto done;
        if(mbedtls_gcm_auth_decrypt(gcm,encoded,iv,12,NULL,0,wire+encoded,16,wire,wire+UP_STEP+16)){
            error=C_FORMAT;break;
        }
        error=control_push(row,peer,wire+UP_STEP+16,size);
        if(error)break;
        if(fd==-2 && !net_lab_image_accept(i))goto done;
        if(fd==-1 && i+size<n && !file_reply(fd,gcm,2,0,base+i+size))goto done;
    }
    if(fd==-2)net_lab_image_end();
    file_reply(fd,gcm,1,error,base+n);
done:
    if(fd==-2)net_lab_image_end();
    if(wire){ink_wipe(wire,2*UP_STEP+16);psram_free(wire);}
}
