/* BK7258 pad snapshots, taken by the single owner of the TF interface.
 * A high bit is meaningful here only in the expected GPIO mode. Use
 * the SDK's GPIO accessor, not a raw MMIO address. Bit 3 disables drive. */
enum {
    TF_IN=1u, TF_LATCH=2u, TF_SENSE=4u, TF_HIZ=8u,
    TF_BIAS=32u, TF_MUX=64u
};
static bool tf_enable_high(void)
{
    unsigned v=bk_gpio_get_value(PIN_TF_EN);
    return (v&(TF_IN|TF_LATCH|TF_SENSE|TF_HIZ|TF_BIAS|TF_MUX))==(TF_IN|TF_LATCH|TF_SENSE);
}
static unsigned tf_external_high(unsigned pin)
{
    unsigned v=bk_gpio_get_value(pin);
    return (v&(TF_IN|TF_SENSE|TF_HIZ|TF_BIAS|TF_MUX))==(TF_IN|TF_SENSE|TF_HIZ);
}
static unsigned tf_idle_lines(void)
{
    return tf_external_high(PIN_SD_CMD) | (tf_external_high(PIN_SD_D0)<<1);
}
static unsigned tf_mux_mask(void)
{
    const unsigned pins[]={PIN_SD_CLK,PIN_SD_CMD,PIN_SD_D0};
    unsigned mask=0;
    for(unsigned i=0;i<3;i++){
        unsigned v=bk_gpio_get_value(pins[i]);
        if((v&(TF_SENSE|TF_HIZ|TF_MUX))==(TF_HIZ|TF_MUX))mask|=1u<<i;
    }
    return mask;
}
