/* PCB1 owns the TF rail on P8. The SDK retries initialization on a
 * single supply interval. Probe once here, before FatFs sees the card,
 * so that ONE retry can include a real low interval on the enable pin.
 * The SDK returns immediately on an already initialized SD host.
 * No retry of f_mount, a sector write, sync, rename or application data. */
enum { TF_OFF_MS=650u, TF_NORMAL_MS=20u, TF_RECOVER_MS=240u };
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
/* PCB1 pulls CMD/D0 up to the switched rail (F9 R30/R31). After a timeout,
 * card_stop() has disabled both outputs and pulls. Sample these inputs
 * only BEFORE handing the pins back to SDIO. These are digital levels,
 * not a voltage measurement or evidence of a card response. */
static unsigned tf_lines(void)
{
    return (board_level(PIN_SD_CMD)?1u:0u) | (board_level(PIN_SD_D0)?2u:0u);
}

bool card_start(void)
{
    if(card_meter_active()){card_meter_stop();return false;}
    tf_no_reply=false;
    uint32_t epoch=card_change_count();
    for(unsigned attempt=0;attempt<2;attempt++){
        if(attempt)rtos_delay_milliseconds(TF_OFF_MS);
        if(!same_socket(epoch))return false;
        unsigned off=attempt?tf_lines():0u;
        board_output(PIN_TF_EN,true);
        rtos_delay_milliseconds(attempt?TF_RECOVER_MS:TF_NORMAL_MS);
        if(attempt && same_socket(epoch)){
            unsigned on=tf_lines();
            BK_LOGI("ink","TFBUS=%u,%u\r\n",off,on);
            (void)off;
            if(on==3u){
                /* Enable weak pulls only after the switched rail rises. */
                bk_gpio_pull_up(PIN_SD_CMD);
                bk_gpio_pull_up(PIN_SD_D0);
                tf_wake(epoch);
            }
        }
        if(!same_socket(epoch) || gpio_sdio_one_line_sel(GPIO_SDIO_MAP_MODE1)!=BK_OK){
            card_stop();
            return false;
        }
        if(attempt){
            /* Match the SDK's one-line host pad setup on the retry. */
            const unsigned pins[]={PIN_SD_CLK,PIN_SD_CMD,PIN_SD_D0};
            for(unsigned i=0;i<3;i++){
                bk_gpio_pull_up(pins[i]);
                bk_gpio_set_capacity(pins[i],3);
            }
        }
        int rc=bk_sd_card_init();
        bool same=same_socket(epoch);
        if(rc==BK_OK && same){
            if(attempt)BK_LOGI("ink","TFPROBE=2,0\r\n");
            return true;
        }
        card_stop();
        BK_LOGW("ink","TFPROBE=%u,%d\r\n",attempt+1u,rc);
        if(!same || !same_socket(epoch) || rc!=BK_ERR_SDIO_HOST_CMD_RSP_TIMEOUT)
            return false;
    }
    tf_no_reply=true;
    return false;
}
