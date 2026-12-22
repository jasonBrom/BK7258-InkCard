#pragma once
#include <stdint.h>
enum { ADC_4,ADC_SCLK_XTAL_26M,ADC_CONTINUOUS_MODE,ADC_SATURATE_MODE_3,ADC_VOL_DIV_1,ADC_VOL_DIV_NONE,ADC_VOL_DIV_3 };
typedef struct {unsigned chan,adc_mode,src_clk,clk,saturate_mode,steady_ctrl,vol_div;} adc_config_t;
int bk_adc_acquire(void);
int bk_adc_init(unsigned);
int bk_adc_chan_init_gpio(unsigned);
int bk_adc_set_config(adc_config_t*);
int bk_adc_start(void);
int bk_adc_read(uint16_t*,unsigned);
int bk_adc_data_calculate(uint16_t,unsigned);
void bk_adc_stop(void);
void bk_adc_deinit(unsigned);
void bk_adc_release(void);
