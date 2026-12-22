#pragma once
#include <stdint.h>
typedef unsigned spi_id_t;
enum { SPI_ID_1, SPI_ROLE_MASTER, SPI_BIT_WIDTH_8BITS, SPI_POLARITY_LOW, SPI_PHASE_1ST_EDGE, SPI_4WIRE_MODE, SPI_MSB_FIRST };
typedef struct { unsigned role,bit_width,polarity,phase,wire_mode,baud_rate,bit_order; } spi_config_t;
int bk_spi_driver_init(void);
int bk_spi_init(spi_id_t, const spi_config_t*);
int bk_spi_deinit(spi_id_t);
int bk_spi_register_tx_finish_isr(spi_id_t,void(*)(spi_id_t,void*),void*);
int bk_spi_unregister_tx_finish_isr(spi_id_t);
int bk_spi_write_bytes_async(spi_id_t,const void*,uint32_t);
