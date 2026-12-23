/* PCB1 owns the TF rail on P8. The SDK retries initialization on a
 * single supply interval. Probe once here, before FatFs sees the card,
 * so that ONE retry can include a real low interval on the enable pin.
 * The SDK returns immediately on an already initialized SD host.
 * No retry of f_mount, a sector write, sync, rename or application data. */
enum { TF_OFF_MS=650u, TF_NORMAL_MS=20u, TF_RECOVER_MS=320u };
static bool tf_no_reply;
bool card_no_reply(void){return tf_no_reply;}

bool card_sync(void){return card_present() && bk_sd_card_rw_sync()==BK_OK;}

void card_stop(void)
{
    if(card_meter_active()){card_meter_stop();return;}
    bk_sd_card_deinit();
    board_input(PIN_SD_CLK);
    board_input(PIN_SD_CMD);
    board_input(PIN_SD_D0);
    board_output(PIN_TF_EN,false);
}

static bool same_socket(uint32_t epoch)
{
    return card_present() && epoch==card_change_count();
}
/* The selector may report success even if a pin still belongs to a
 * different peripheral. Start from released pins. Keep CLK low while
 * the switched rail rises, never feed the card through CMD or DAT0. */
static void tf_prepare(void)
{
    board_input(PIN_SD_CLK);
    board_input(PIN_SD_CMD);
    board_input(PIN_SD_D0);
    bk_gpio_set_output_low(PIN_SD_CLK);
    bk_gpio_enable_output(PIN_SD_CLK);
}

bool card_start(void)
{
    if(card_meter_active()){card_meter_stop();return false;}
    tf_no_reply=false;
    uint32_t epoch=card_change_count();
    for(unsigned attempt=0;attempt<2;attempt++){
        if(attempt)rtos_delay_milliseconds(TF_OFF_MS);
        if(!same_socket(epoch))return false;
        tf_prepare();
        unsigned off=attempt?tf_idle_lines():0u;
        board_output(PIN_TF_EN,true);
        bk_gpio_enable_input(PIN_TF_EN);
        rtos_delay_milliseconds(attempt?TF_RECOVER_MS:TF_NORMAL_MS);
        if(!same_socket(epoch) || !tf_enable_high()){
            BK_LOGW("ink","TFPADS=%u,0,0\r\n",attempt+1u);
            card_stop();
            return false;
        }
        if(attempt){
            unsigned on=tf_idle_lines();
            BK_LOGI("ink","TFBUS=%u,%u\r\n",off,on);
            (void)off;
            if(on==3u){
                /* Enable weak pulls only after the switched rail rises. */
                bk_gpio_pull_up(PIN_SD_CMD);
                bk_gpio_pull_up(PIN_SD_D0);
                tf_wake(epoch);
            }
        }
        if(!same_socket(epoch) || !tf_enable_high() || gpio_sdio_one_line_sel(GPIO_SDIO_MAP_MODE1)!=BK_OK){
            card_stop();
            return false;
        }
        unsigned mux=tf_mux_mask();
        if(mux!=7u){
            BK_LOGW("ink","TFPADS=%u,1,%u\r\n",attempt+1u,mux);
            card_stop();
            return false;
        }
        if(attempt){
            /* Match the SDK's one-line host pad setup on the retry. */
            const unsigned pins[]={PIN_SD_CLK,PIN_SD_CMD,PIN_SD_D0};
            for(unsigned i=0;i<3;i++){
                if(i)bk_gpio_pull_up(pins[i]);
                bk_gpio_set_capacity(pins[i],3);
            }
        }
        int rc=bk_sd_card_init();
        bool same=same_socket(epoch);
        if(rc==BK_OK && same){
            if(attempt)BK_LOGI("ink","TFPROBE=2,0\r\n");
            return true;
        }
        unsigned enabled=tf_enable_high()?1u:0u;
        mux=tf_mux_mask();
        card_stop();
        BK_LOGW("ink","TFPADS=%u,%u,%u\r\n",attempt+1u,enabled,mux);
        (void)enabled;
        BK_LOGW("ink","TFPROBE=%u,%d\r\n",attempt+1u,rc);
        if(!same || !same_socket(epoch) || rc!=BK_ERR_SDIO_HOST_CMD_RSP_TIMEOUT)
            return false;
    }
    tf_no_reply=true;
    return false;
}
