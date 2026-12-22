#pragma once
#include <stdint.h>
typedef void *beken_semaphore_t;
typedef void *beken_thread_t;
typedef int bk_err_t;
#define BK_OK 0
#define BEKEN_NEVER_TIMEOUT 0xffffffffu
#define BK_LOGI(...) ((void)0)
unsigned rtos_get_time(void);
void rtos_delay_milliseconds(unsigned);
int rtos_init_semaphore(beken_semaphore_t*,unsigned);
int rtos_get_semaphore(beken_semaphore_t*,unsigned);
int rtos_set_semaphore(beken_semaphore_t*);
uint32_t rtos_enter_critical(void);
void rtos_exit_critical(uint32_t);
int rtos_create_thread(beken_thread_t*,unsigned,const char*,void(*)(void*),unsigned,void*);

typedef void *beken_mutex_t;
int rtos_init_mutex(beken_mutex_t *);
int rtos_lock_mutex(beken_mutex_t *);
int rtos_unlock_mutex(beken_mutex_t *);
