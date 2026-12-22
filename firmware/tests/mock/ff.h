#pragma once
#include <stddef.h>
#include <stdint.h>
typedef unsigned UINT;
typedef size_t FSIZE_t;
typedef uint32_t DWORD;
#define FF_MIN_SS 512
#define FF_MAX_SS 4096
typedef struct { int registered; uint32_t free_clst,n_fatent; uint16_t csize,ssize; uint8_t fs_type; } FATFS;
typedef struct { FSIZE_t pos; } FIL;
typedef enum { FR_OK, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_INVALID_OBJECT, FR_NO_FILE, FR_EXIST } FRESULT;
enum { FA_READ=1, FA_WRITE=2, FA_OPEN_ALWAYS=4, FA_CREATE_ALWAYS=8 };
FSIZE_t mock_size(void);
#define f_size(f) mock_size()
FRESULT f_mkdir(const char*);
FRESULT f_mount(FATFS*,const char*,int);
FRESULT f_getfree(const char*,DWORD*,FATFS**);
FRESULT f_open(FIL*,const char*,int);
FRESULT f_close(FIL*);
FRESULT f_lseek(FIL*,FSIZE_t);
FRESULT f_truncate(FIL*);
FRESULT f_read(FIL*,void*,UINT,UINT*);
FRESULT f_write(FIL*,const void*,UINT,UINT*);
FRESULT f_sync(FIL*);

enum { FA_CREATE_NEW=16, AM_DIR=16, AM_RDO=1 };
typedef struct { unsigned fattrib; FSIZE_t fsize; } FILINFO;
FRESULT f_stat(const char*,FILINFO*);
FRESULT f_rename(const char*,const char*);
FRESULT f_unlink(const char*);
