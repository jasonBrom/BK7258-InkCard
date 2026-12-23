/* Native one-bit SD only. Run after a fresh power interval on the
 * command-timeout path, with SDIO deinitialized and external CMD/D0 pull-ups powered.
 * CMD is driven low or released, never actively high. DAT0 stays input.
 * No addressing, data command or write. The SDK still owns the mount. */
enum { TF_WAKE_CLOCKS=96, TF_RESPONSE_LIMIT=64 };

static bool tf_clock(void)
{
    bk_delay_us(4);
    bk_gpio_set_output_value(PIN_SD_CLK,true);
    bool bit=board_level(PIN_SD_CMD);
    bk_delay_us(3);
    bk_gpio_set_output_value(PIN_SD_CLK,false);
    return bit;
}

/* Observe CMD also during transmission. A mismatched pad read is
 * diagnostic only. Never send a second frame on a stuck command line. */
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

static void tf_wake(uint32_t epoch)
{
    static const uint8_t idle[]={0x40,0,0,0,0,0x95};
    static const uint8_t cond[]={0x48,0,0,1,0xaa,0x87};
    unsigned stage=0,wait=0;
    board_output(PIN_SD_CLK,false);
    /* Unlike set_output_value(), set_output_low() only presets the
     * output latch. Keep CMD released during all the startup clocks. */
    bk_gpio_set_output_low(PIN_SD_CMD);
    bk_gpio_disable_output(PIN_SD_CMD);
    /* Read both levels at the host pad. This does not establish
     * continuity across the CLK series resistor (F9 R39) or the CLK spring in the socket. */
    unsigned low=0,high=0,quiet=0,d0_low=0;
    bk_gpio_enable_input(PIN_SD_CLK);
    uint32_t begin=(uint32_t)bk_aon_rtc_get_us();
    for(unsigned i=0;i<TF_WAKE_CLOCKS;i++){
        bk_delay_us(3);
        low+=!board_level(PIN_SD_CLK);
        bk_gpio_set_output_value(PIN_SD_CLK,true);
        bk_delay_us(2);
        high+=board_level(PIN_SD_CLK);
        quiet+=board_level(PIN_SD_CMD) && board_level(PIN_SD_D0);
        bk_gpio_set_output_value(PIN_SD_CLK,false);
    }
    uint32_t elapsed=(uint32_t)bk_aon_rtc_get_us()-begin;
    if(low!=TF_WAKE_CLOCKS || high!=TF_WAKE_CLOCKS || quiet!=TF_WAKE_CLOCKS)goto release;
    if(!same_socket(epoch) || !board_level(PIN_SD_CMD))goto release;
    stage=1;
    if(!tf_send_frame(idle))goto release;
    /* DAT0 should remain high in native idle. Observe it without
     * driving the data line or trying to switch the card to SPI. */
    for(unsigned i=0;i<64;i++){
        (void)tf_clock();
        d0_low+=!board_level(PIN_SD_D0);
    }
    rtos_delay_milliseconds(50);
    if(!same_socket(epoch) || !board_level(PIN_SD_CMD))goto release;
    stage=2;
    if(!tf_send_frame(cond))goto release;
    stage=3;
    /* R7 starts with a zero. Accept only the complete standard echo,
     * including the echoed voltage, check pattern, CRC7 and end bit. */
    for(;wait<TF_RESPONSE_LIMIT;wait++){
        if(tf_clock())continue;
        uint64_t bits=0;
        for(unsigned i=1;i<48;i++)bits=(bits<<1)|(unsigned)tf_clock();
        stage=bits==0x08000001aa13ULL ? 5u : 4u;
        break;
    }
release:
    bk_gpio_disable_output(PIN_SD_CMD);
    for(unsigned i=0;i<10;i++)(void)tf_clock();
    board_input(PIN_SD_CLK);
    BK_LOGI("ink","TFCLK=%u,%u,%u,%u,%u\r\n",low,high,quiet,(unsigned)elapsed,d0_low);
    (void)elapsed;(void)d0_low;
    BK_LOGI("ink","TFWIRE=%u,%u\r\n",stage,wait);
    (void)stage;
}
