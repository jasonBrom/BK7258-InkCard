/* Native SD, one line. A bounded second start after the SDK times out.
 * Only CLK is push-pull. CMD is driven low or released and DAT0 is
 * input only. Never select SPI, address a sector or infer a mount here. */
enum { TF_WAKE_CLOCKS=256, TF_RESPONSE_LIMIT=64, TF_GAP=128 };
static bool tf_clock(void)
{
    bk_delay_us(2);
    bk_gpio_set_output_high(PIN_SD_CLK);
    bk_delay_us(1);
    bool bit=(bk_gpio_get_value(PIN_SD_CMD)&TF_IN)!=0;
    bk_gpio_set_output_low(PIN_SD_CLK);
    return bit;
}

static bool tf_send_frame(const uint8_t frame[6])
{
    unsigned wrong=0;
    for(unsigned b=0;b<6;b++)for(unsigned mask=128;mask;mask>>=1){
        bool high=(frame[b]&mask)!=0;
        if(high)bk_gpio_disable_output(PIN_SD_CMD);
        else bk_gpio_enable_output(PIN_SD_CMD);
        if(tf_clock()!=high)wrong++;
    }
    bk_gpio_disable_output(PIN_SD_CMD);
    return wrong==0;
}

/* Read a complete native short reply, including the start and end bits.
 * A late, short or malformed reply must never be treated as a valid one. */
static bool tf_response(unsigned *wait,uint64_t *bits)
{
    for(*wait=0;*wait<TF_RESPONSE_LIMIT;(*wait)++){
        if(tf_clock())continue;
        *bits=0;
        for(unsigned i=1;i<48;i++)*bits=(*bits<<1)|(unsigned)tf_clock();
        return true;
    }
    return false;
}
static bool tf_app_reply(uint64_t bits)
{
    if((bits>>40)!=0x37 || !(bits&(1u<<13)))return false;
    unsigned crc=0;
    for(int i=47;i>=8;i--){
        unsigned bit=(unsigned)(bits>>i)&1u;
        crc=((crc<<1)^((bit^(crc>>6))?9u:0u))&127u;
    }
    return (uint8_t)bits==((crc<<1)|1u);
}
static void tf_wake(uint32_t epoch)
{
    static const uint8_t idle[]={0x40,0,0,0,0,0x95};
    static const uint8_t cond[]={0x48,0,0,1,0xaa,0x87};
    static const uint8_t app[]={0x77,0,0,0,0,0x65};
    unsigned stage=0,wait=0,r1=0,latency=0;
    uint64_t bits=0;
    bool vote=bk_pm_module_vote_cpu_freq(PM_DEV_ID_SDIO,PM_CPU_FRQ_480M)==BK_OK;
    /* CLK was preset low by tf_prepare. Set the CMD latch low while
     * its driver is off so '1' always means a high-impedance pad. */
    bk_gpio_disable_output(PIN_SD_CMD);
    bk_gpio_set_output_low(PIN_SD_CMD);
    unsigned low=0,high=0,quiet=0,d0_low=0;
    bk_gpio_enable_input(PIN_SD_CLK);
    uint32_t begin=(uint32_t)bk_aon_rtc_get_us();
    for(unsigned i=0;i<TF_WAKE_CLOCKS;i++){
        bk_delay_us(2);
        low+=!(bk_gpio_get_value(PIN_SD_CLK)&TF_IN);
        bk_gpio_set_output_high(PIN_SD_CLK);
        bk_delay_us(1);
        high+=bk_gpio_get_value(PIN_SD_CLK)&TF_IN;
        quiet+=bk_gpio_get_value(PIN_SD_CMD)&bk_gpio_get_value(PIN_SD_D0)&TF_IN;
        bk_gpio_set_output_low(PIN_SD_CLK);
    }
    uint32_t elapsed=(uint32_t)bk_aon_rtc_get_us()-begin;
    if(low!=TF_WAKE_CLOCKS || high!=TF_WAKE_CLOCKS || quiet!=TF_WAKE_CLOCKS)goto release;
    if(!same_socket(epoch) || !tf_enable_high() || !board_level(PIN_SD_CMD))goto release;
    stage=1;
    if(!tf_send_frame(idle))goto release;
    /* No OS sleep or host remapping between CMD0 and CMD8. */
    for(unsigned i=0;i<TF_GAP;i++){
        (void)tf_clock();
        d0_low+=!(bk_gpio_get_value(PIN_SD_D0)&TF_IN);
    }
    if(!same_socket(epoch) || !tf_enable_high() || !board_level(PIN_SD_CMD))goto release;
    stage=2;
    if(!tf_send_frame(cond))goto release;
    stage=3;
    if(tf_response(&wait,&bits)){
        stage=bits==0x08000001aa13ULL ? 5u : 4u;
        goto release;
    }
    /* Older cards can ignore CMD8. Check native CMD55 separately
     * on an idle bus before handing it back to the normal SDK. */
    if(!same_socket(epoch) || !tf_enable_high() || !board_level(PIN_SD_CMD))goto release;
    r1=1;
    if(!tf_send_frame(app))goto release;
    r1=2;
    if(tf_response(&latency,&bits))r1=tf_app_reply(bits)?4u:3u;
release:
    bk_gpio_disable_output(PIN_SD_CMD);
    if(same_socket(epoch) && tf_enable_high())
        for(unsigned i=0;i<10;i++)(void)tf_clock();
    board_input(PIN_SD_CLK);
    if(vote)bk_pm_module_vote_cpu_freq(PM_DEV_ID_SDIO,PM_CPU_FRQ_DEFAULT);
    BK_LOGI("ink","TFCLK=%u,%u,%u,%u,%u\r\n",low,high,quiet,(unsigned)elapsed,d0_low);
    BK_LOGI("ink","TFWIRE=%u,%u\r\n",stage,wait);
    BK_LOGI("ink","TFR1=%u,%u\r\n",r1,latency);
    (void)elapsed;(void)d0_low;(void)stage;(void)r1;
}
