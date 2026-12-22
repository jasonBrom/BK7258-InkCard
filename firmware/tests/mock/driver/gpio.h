#pragma once
typedef unsigned gpio_id_t;
typedef unsigned gpio_int_type_t;
enum { GPIO_DEV_SPI1_SCK,GPIO_DEV_SPI1_MOSI,GPIO_INT_TYPE_FALLING_EDGE,GPIO_INT_TYPE_RISING_EDGE };
int gpio_dev_map(unsigned,unsigned);
int bk_gpio_clear_interrupt(gpio_id_t);
int bk_gpio_set_interrupt_type(gpio_id_t,gpio_int_type_t);
int bk_gpio_register_isr(gpio_id_t,void(*)(gpio_id_t));
int bk_gpio_enable_interrupt(gpio_id_t);
int bk_gpio_register_wakeup_source(gpio_id_t,gpio_int_type_t);
int bk_gpio_unregister_wakeup_source(gpio_id_t);

#include <stdint.h>
int gpio_dev_unmap(unsigned);
int bk_gpio_disable_output(unsigned);
int bk_gpio_disable_input(unsigned);
int bk_gpio_disable_pull(unsigned);
uint32_t bk_gpio_get_value(unsigned);
