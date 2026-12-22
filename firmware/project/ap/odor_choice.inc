/* Keep the previously active TF model intact. If a requested installation of
 * the factory payload fails and a different valid model is still on that card,
 * remember only the conflicting CRC. A different model always takes priority.
 * No marker is necessary for a missing card or an empty slot. */
typedef struct { uint32_t factory,prior,inverse; } odor_pref_t;
static bool pref_seen;
static uint32_t pref_id;
static uint32_t odor_read_preference(void)
{
    odor_pref_t q={0};
    return bk_get_env_enhance("ink.hp.prev",&q,sizeof q)==(int)sizeof q &&
        q.factory==inference_builtin_id() && q.inverse==~q.prior && q.prior!=q.factory?q.prior:0;
}
static uint32_t odor_prior(void)
{
    if(!pref_seen){pref_id=odor_read_preference();pref_seen=true;}
    return pref_id;
}
static void odor_set_prior(uint32_t old)
{
    if(old==odor_prior()){air_usb_preference(old,1);return;}
    odor_pref_t q={inference_builtin_id(),old,~old};
    bool saved=bk_set_env_enhance("ink.hp.prev",&q,sizeof q)==EF_NO_ERR &&
               odor_read_preference()==old;
    pref_id=old;pref_seen=true;
    air_usb_preference(old,saved?2u:3u);
}
static uint8_t install_odor(const uint8_t *src,unsigned size,uint32_t id,uint32_t epoch)
{
    uint8_t rc=storage_install_model(src,size,id,epoch);
    if(!rc){
        if(odor_prior())odor_set_prior(0);
    }else if(rc==6 && id==inference_builtin_id() && card_present() &&
             epoch==card_change_count() && !board_level(PIN_USB_PRESENT_N)){
        uint32_t old=inference_disk_id();
        if(old && old!=id && card_present() && epoch==card_change_count() &&
           !board_level(PIN_USB_PRESENT_N))odor_set_prior(old);
    }
    return rc;
}
