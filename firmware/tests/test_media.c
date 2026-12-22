#include "storage.h"
#include "ff.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

enum { PHOTO_SIZE = BADGE_FB_SIZE + 12 };
typedef struct {
    char name[13];
    uint8_t bytes[PHOTO_SIZE + 1];
    FSIZE_t size;
} file_t;

static file_t files[8], *opened;
static FATFS *mounted;
static FIL *handle;
static bool powered, present = true;
static uint32_t edges;
bool card_present(void){return present;}
uint32_t card_change_count(void){return edges;}
static unsigned power_ups, power_downs, reads, syncs;
static enum {
    OK, MOUNT_ERROR, OPEN_ERROR, CLOSE_ERROR, SHORT_READ, SHORT_PAYLOAD,
    SHORT_WRITE, PULL_READ, PULL_WRITE, FILE_SYNC_ERROR, CARD_SYNC_ERROR, SEEK_ERROR
} fault;

static void idle(void)
{
    assert(!opened && !handle && !mounted && !powered && power_ups == power_downs);
}

bool card_start(void)
{
    idle();
    if (!present) return false;
    powered = true;
    power_ups++;
    return true;
}

void card_stop(void)
{
    assert(powered && !mounted && !handle);
    powered = false;
    power_downs++;
}

bool card_sync(void)
{
    assert(powered && mounted && !handle);
    syncs++;
    return present && fault != CARD_SYNC_ERROR;
}

FRESULT f_mount(FATFS *fs, const char *path, int now)
{
    assert(powered && !handle && !strcmp(path, "1:"));
    if (fs) {
        assert(!mounted && now == 1);
        mounted = fs; /* FatFs registers the work area even on mount failure. */
        mounted->registered = 1;
        return fault == MOUNT_ERROR ? FR_NOT_READY : FR_OK;
    }
    assert(mounted && mounted->registered && now == 0);
    mounted->registered = 0;
    mounted = NULL;
    return FR_OK;
}

static file_t *lookup(const char *name, bool create)
{
    for (unsigned i = 0; i < sizeof(files)/sizeof(files[0]); i++) {
        if (!strcmp(files[i].name, name)) return &files[i];
        if (!files[i].name[0] && create) {
            assert(strlen(name) < sizeof(files[i].name));
            strcpy(files[i].name, name);
            return &files[i];
        }
    }
    return NULL;
}

FRESULT f_open(FIL *fp, const char *path, int mode)
{
    assert(mounted && mounted->registered && !handle && !strncmp(path, "1:/", 3));
    if (fault == OPEN_ERROR) return FR_DISK_ERR;
    assert(mode == FA_READ || mode == (FA_WRITE | FA_OPEN_ALWAYS) ||
           mode == (FA_WRITE | FA_CREATE_ALWAYS));
    opened = lookup(path + 3, (mode & FA_WRITE) != 0);
    if (!opened) return FR_NO_FILE;
    if (mode & FA_CREATE_ALWAYS) opened->size = 0;
    handle = fp;
    fp->pos = 0;
    return FR_OK;
}

FRESULT f_close(FIL *fp)
{
    assert(handle == fp && opened);
    handle = NULL;
    opened = NULL;
    return present && fault != CLOSE_ERROR ? FR_OK : FR_DISK_ERR;
}

FSIZE_t mock_size(void)
{
    assert(handle && opened);
    return opened->size;
}

FRESULT f_lseek(FIL *fp, FSIZE_t pos)
{
    assert(handle == fp && pos <= opened->size);
    if (fault == SEEK_ERROR) return FR_DISK_ERR;
    fp->pos = pos;
    return FR_OK;
}

FRESULT f_sync(FIL *fp)
{
    assert(fp == handle && opened);
    return present && fault != FILE_SYNC_ERROR ? FR_OK : FR_DISK_ERR;
}

FRESULT f_read(FIL *fp, void *dst, UINT bytes, UINT *done)
{
    assert(fp == handle && fp->pos + bytes <= opened->size);
    reads++;
    if (bytes && (fault == SHORT_READ || (fault == SHORT_PAYLOAD && fp->pos == 12))) bytes--;
    memcpy(dst, opened->bytes + fp->pos, bytes);
    fp->pos += bytes;
    *done = bytes;
    if (fault == PULL_READ) present = false;
    return present ? FR_OK : FR_DISK_ERR;
}

FRESULT f_write(FIL *fp, const void *src, UINT bytes, UINT *done)
{
    assert(fp == handle && fp->pos + bytes <= sizeof(opened->bytes));
    if (bytes && (fault == SHORT_WRITE || fault == PULL_WRITE)) bytes--;
    memcpy(opened->bytes + fp->pos, src, bytes);
    fp->pos += bytes;
    opened->size = fp->pos;
    *done = bytes;
    if (fault == PULL_WRITE) present = false;
    return present ? FR_OK : FR_DISK_ERR;
}

static void file_tests(void)
{
    char data[10];
    assert(storage_size(NULL) == -2 && storage_size("../A") == -2);
    assert(storage_size("1:BAD") == -2 && storage_size("123456789.BIN") == -2);
    assert(power_ups == 0);
    assert(storage_size("LOG.TXT") == -1);
    assert(storage_write("LOG.TXT", "abcdef", 6));
    assert(storage_write("LOG.TXT", "xy", 2));
    assert(storage_add("LOG.TXT", "345", 3) && syncs == 3);
    assert(storage_size("LOG.TXT") == 5);
    assert(!storage_read("LOG.TXT", data, 4) && !storage_read("LOG.TXT", data, 6));
    assert(!reads && storage_read("LOG.TXT", data, 5) && !memcmp(data, "xy345", 5));
    memset(data,0,sizeof data);
    assert(storage_head("LOG.TXT",data,3)==5 && !memcmp(data,"xy3",3) && data[3]==0);
    assert(storage_head("LOG.TXT",data,10)==5 && !memcmp(data,"xy345",5));
    assert(storage_head("LOG.TXT",NULL,1)==-2 && storage_head("LOG.TXT",data,513)==-2);
    fault = SHORT_READ;
    assert(storage_head("LOG.TXT",data,1)==-2);
    assert(!storage_read("LOG.TXT", data, 5));
    fault = SEEK_ERROR;
    assert(!storage_add("LOG.TXT", "!", 1) && storage_size("LOG.TXT") == 5);
    fault = PULL_READ;
    assert(!storage_read("LOG.TXT", data, 5));
    assert(!present && storage_size("LOG.TXT") == -2);
    present = true;
    fault = PULL_WRITE;
    assert(!storage_write("TMP.BIN", "xyz", 3) && !present);
    idle();
    present = true;
    fault = OK;
    assert(storage_size("TMP.BIN") == 2);
    fault = SHORT_WRITE;
    assert(!storage_write("TMP.BIN", "0123", 4));
    fault = FILE_SYNC_ERROR;
    assert(!storage_add("TMP.BIN", "!", 1));
    fault = CARD_SYNC_ERROR;
    assert(!storage_write("TMP.BIN", "123", 3));
    fault = CLOSE_ERROR;
    assert(!storage_read("TMP.BIN", data, 3) && storage_size("TMP.BIN") == -2);
    fault = OPEN_ERROR;
    assert(storage_size("TMP.BIN") == -2);
    fault = MOUNT_ERROR;
    assert(!storage_write("TMP.BIN", "!", 1) && storage_size("TMP.BIN") == -2);
    fault = OK;
    lookup("TMP.BIN", false)->size = (FSIZE_t)INT_MAX + 1u;
    assert(storage_size("TMP.BIN") == -2);
    idle();
}

static void photo_tests(void)
{
    static uint8_t frame[BADGE_FB_SIZE];
    uint8_t ids[5] = {255, 255, 255, 255, 255};
    file_t *photo = lookup("BADGE.BIN", true);
    photo->size = PHOTO_SIZE;
    memcpy(photo->bytes, "BKG1\xe0\x01\x20\x03", 8);
    for (unsigned i = 0; i < BADGE_FB_SIZE; i++) photo->bytes[12+i] = (uint8_t)(i * 13);
    uint32_t crc = badge_crc32(photo->bytes + 12, BADGE_FB_SIZE);
    for (unsigned i = 0; i < 4; i++) photo->bytes[8+i] = (uint8_t)(crc >> (i*8));
    assert(photo_load("BADGE.BIN", frame) && !memcmp(frame, photo->bytes + 12, sizeof(frame)));
    unsigned before = reads;
    photo->size--;
    assert(!photo_load("BADGE.BIN", frame));
    photo->size += 2;
    assert(!photo_load("BADGE.BIN", frame) && reads == before);
    photo->size--;
    photo->bytes[6] ^= 1;
    assert(!photo_load("BADGE.BIN", frame));
    photo->bytes[6] ^= 1;
    photo->bytes[501] ^= 1;
    assert(!photo_load("BADGE.BIN", frame));
    photo->bytes[501] ^= 1;
    fault = SHORT_READ;
    assert(!photo_load("BADGE.BIN", frame));
    fault = SHORT_PAYLOAD;
    assert(!photo_load("BADGE.BIN", frame));
    fault = OK;
    lookup("IMG001.BIN", true)->size = PHOTO_SIZE - 1;
    lookup("IMG003.BIN", true)->size = PHOTO_SIZE;
    lookup("IMG021.BIN", true)->size = PHOTO_SIZE + 1;
    lookup("IMG099.BIN", true)->size = PHOTO_SIZE;
    /* The catalog checks only length. The pixel CRC is checked on load. */
    assert(photo_index(ids, 0) == 0 && ids[0] == 255);
    assert(photo_index(ids, 2) == 2 && ids[0] == 0 && ids[1] == 3 && ids[2] == 255);
    assert(photo_index(ids, 5) == 3 && ids[2] == 99 && ids[3] == 255);
    assert(!photo_load("IMG003.BIN", frame));
    fault = MOUNT_ERROR;
    assert(photo_index(ids, 5) == 0 && !photo_load("BADGE.BIN", frame));
    fault = OPEN_ERROR;
    assert(photo_index(ids, 5) == 0);
    fault = OK;
    present = false;
    assert(photo_index(ids, 5) == 0 && !photo_load("BADGE.BIN", frame));
    present = true;
    assert(photo_load("BADGE.BIN", frame));
    idle();
}

int main(void)
{
    file_tests();
    photo_tests();
    unsigned stamp=power_ups;
    storage_read_begin();
    uint8_t frame[BADGE_FB_SIZE];
    uint8_t ids[8];
    assert(photo_index(ids,8)==3 && photo_load("BADGE.BIN",frame));
    assert(storage_size("BADGE.BIN")==PHOTO_SIZE);
    assert(!storage_write("TMP.BIN","x",1));
    assert(power_ups==stamp+1 && powered);
    edges+=2;
    assert(storage_size("BADGE.BIN")==-2 && photo_index(ids,8)==0);
    storage_read_end();idle();
    assert(power_ups==stamp+1);
    fault=MOUNT_ERROR;storage_read_begin();
    assert(storage_size("BADGE.BIN")==-2);storage_read_end();idle();
    fault=OK;
    assert(storage_size("BADGE.BIN")==PHOTO_SIZE);idle();
    puts("PASS TF read group single mount, independent writes, failed mount, rapid reinsertion during display");
    puts("PASS media: FatFs lifecycle, rail cleanup, short I/O, removal, sync, exact reads, sparse photos, CRC");
    return 0;
}
