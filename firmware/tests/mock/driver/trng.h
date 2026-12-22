#pragma once
#include <stddef.h>
int bk_trng_driver_init(void);
int bk_fill_rand(void *buff,size_t len);
