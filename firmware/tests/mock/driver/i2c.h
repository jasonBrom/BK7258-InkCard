#pragma once
#include <stdint.h>
enum { I2C_ID_0, I2C_MEM_ADDR_SIZE_16BIT=2, I2C_MEM_ADDR_SIZE_8BIT=1, I2C_ADDR_MODE_7BIT=7 };
typedef struct {unsigned baud_rate,addr_mode;} i2c_config_t;
typedef struct {unsigned dev_addr,mem_addr,data_size,mem_addr_size,timeout_ms;uint8_t *data;} i2c_mem_param_t;
int bk_i2c_deinit(unsigned);
int bk_i2c_driver_init(void);
int bk_i2c_init(unsigned,i2c_config_t*);
int bk_i2c_memory_write(unsigned,i2c_mem_param_t*);
int bk_i2c_memory_read(unsigned,i2c_mem_param_t*);
