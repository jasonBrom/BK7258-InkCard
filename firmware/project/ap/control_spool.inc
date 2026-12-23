/* An add-only original is not visible on the shelf until all windows
 * pass readback and the complete stream passes its CRC. Stale temporary
 * files from an interrupted power supply are never reused or replaced. */
bool control_spool(char tmp[20],unsigned pos,const uint8_t *data,unsigned bytes,uint32_t epoch)
{
    if(!same(epoch) || !bytes || bytes>CONTROL_WINDOW || (!!pos!=!!*tmp))return false;
    storage_read_begin();
    FIL f;
    char path[20];
    bool ok=storage_ready() && same(epoch);
    if(pos)strcpy(path,tmp);
    else ok=ok && available(path,'T',epoch);
    if(ok && f_open(&f,path,FA_WRITE|(pos?FA_OPEN_EXISTING:FA_CREATE_NEW))==FR_OK){
        if(!pos)strcpy(tmp,path);
        ok=f_size(&f)==pos && f_lseek(&f,pos)==FR_OK && f_tell(&f)==pos;
        for(unsigned i=0;ok && i<bytes;){
            UINT n=bytes-i>16384?16384:bytes-i,got=0;
            ok=same(epoch) && f_write(&f,data+i,n,&got)==FR_OK && got==n;
            i+=n;
        }
        ok=f_close(&f)==FR_OK && ok && same(epoch) && card_sync();
    }else ok=false;
    storage_read_end();
    if(!ok || !same(epoch))return false;
    storage_read_begin();
    if(storage_ready() && same(epoch) && f_open(&f,path,FA_READ)==FR_OK){
        uint8_t probe[512];
        ok=f_size(&f)==pos+bytes && f_lseek(&f,pos)==FR_OK && f_tell(&f)==pos;
        for(unsigned i=0;ok && i<bytes;){
            UINT n=bytes-i>sizeof probe?sizeof probe:bytes-i,got=0;
            ok=same(epoch) && f_read(&f,probe,n,&got)==FR_OK && got==n && !memcmp(probe,data+i,n);
            i+=n;
        }
        ok=f_close(&f)==FR_OK && ok;
    }else ok=false;
    storage_read_end();
    return ok && same(epoch);
}
bool control_spool_finish(const char *tmp,const char *name,unsigned n,uint32_t epoch)
{
    if(!same(epoch) || !*tmp || !*name || strlen(name)>12 || strpbrk(name,":/\\"))return false;
    char dest[20];
    snprintf(dest,sizeof dest,"1:/%s",name);
    FILINFO info;
    storage_read_begin();
    bool ok=storage_ready() && same(epoch) && f_stat(tmp,&info)==FR_OK && info.fsize==n &&
        file_state(dest)==0 && same(epoch) && f_rename(tmp,dest)==FR_OK && card_sync();
    storage_read_end();
    return ok && same(epoch);
}
void control_spool_drop(const char *tmp,uint32_t epoch)
{
    if(!same(epoch) || !*tmp)return;
    storage_read_begin();
    if(storage_ready() && same(epoch) && f_unlink(tmp)==FR_OK)card_sync();
    storage_read_end();
}
