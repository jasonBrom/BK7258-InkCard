/* A local, one-shot supply measurement. Called only by the owner task.
 * No host initialization, file access, repeated trigger or settings. */
enum { TF_METER_MS=60000u };
static struct {
    bool active,inserted;
    uint32_t since,epoch;
} tf_meter;

bool card_meter_active(void){return tf_meter.active;}

void card_meter_stop(void)
{
    if(!tf_meter.active)return;
    board_output(PIN_TF_EN,false);
    tf_meter.active=false;
    BK_LOGI("ink","TFMETER=0,%u\r\n",(unsigned)(rtos_get_time()-tf_meter.since));
}

static unsigned tf_meter_lines(void)
{
    return (board_level(PIN_TF_EN)?4u:0u) |
           (board_level(PIN_SD_D0)?2u:0u) | (board_level(PIN_SD_CMD)?1u:0u);
}

uint32_t card_meter_poll(bool allow)
{
    if(!tf_meter.active)return 0;
    uint32_t age=rtos_get_time()-tf_meter.since;
    if(!allow || age>=TF_METER_MS || board_level(PIN_USB_PRESENT_N) ||
       tf_meter.epoch!=card_change_count() || tf_meter.inserted!=card_present() ||
       tf_meter_lines()!=7u){
        card_meter_stop();
        return 0;
    }
    return TF_METER_MS-age;
}

bool card_meter_start(void)
{
    if(tf_meter.active || board_level(PIN_USB_PRESENT_N))return false;
    tf_meter.epoch=card_change_count();
    tf_meter.inserted=card_present();
    board_input(PIN_SD_CLK);
    board_input(PIN_SD_CMD);
    board_input(PIN_SD_D0);
    tf_meter.since=rtos_get_time();
    tf_meter.active=true;
    board_output(PIN_TF_EN,true);
    bk_gpio_enable_input(PIN_TF_EN);
    rtos_delay_milliseconds(80);
    BK_LOGI("ink","TFMETER=1,%u,%u\r\n",tf_meter.inserted?1u:0u,tf_meter_lines());
    return card_meter_poll(true)!=0;
}
