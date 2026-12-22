#include "board_io.h"
#include "ff.h"
#include <string.h>

/* A cut during f_write can leave the final CSV record without its newline.
 * Repair only an interrupted numeric record, never an arbitrary existing file. */
static FRESULT append_position(FIL *file)
{
    FSIZE_t end = f_size(file);
    if (!end) return FR_OK;
    char tail[160];
    UINT n = end < sizeof(tail) ? (UINT)end : sizeof(tail), read = 0;
    FRESULT r = f_lseek(file, end - n);
    if (r != FR_OK) return r;
    r = f_read(file, tail, n, &read);
    if (r != FR_OK || read != n) return r == FR_OK ? FR_DISK_ERR : r;
    if (tail[n-1] == '\n') return FR_OK;
    UINT cut = n;
    while (cut && tail[cut-1] != '\n') {
        char c = tail[--cut];
        if ((c < '0' || c > '9') && c != ',' && c != '-' && c != '\r') return FR_INVALID_OBJECT;
    }
    if (!cut && end > n) return FR_INVALID_OBJECT;
    r = f_lseek(file, end - n + cut);
    return r == FR_OK ? f_truncate(file) : r;
}

static int append_numeric(const char *path,const char *line)
{
    if (!card_present()) return -1;
    if (!card_start()) return FR_NOT_READY;
    FATFS fs;
    FIL file;
    FRESULT r = f_mount(&fs, "1:", 1);
    if (r == FR_OK) r = f_open(&file, path, FA_OPEN_ALWAYS | FA_WRITE | FA_READ);
    if (r == FR_OK) {
        r = append_position(&file);
        UINT n = (UINT)strlen(line), written = 0;
        if (r == FR_OK) r = f_write(&file, line, n, &written);
        if (r == FR_OK && written != n) r = FR_DISK_ERR;
        if (r == FR_OK) r = f_sync(&file);
        FRESULT closed = f_close(&file);
        if (r == FR_OK) r = closed;
        if (r == FR_OK && !card_sync()) r = FR_DISK_ERR;
    }
    /* FatFs registers fs even when the immediate mount fails. */
    f_mount(NULL, "1:", 0);
    card_stop();
    return r;
}

int storage_append(const char *line){return append_numeric("1:/BADGE.CSV",line);}
int storage_air2(const char *line){return append_numeric("1:/AIR2.CSV",line);}

bool storage_image(uint8_t *pixels)
{
    if (!card_start()) return false;
    FATFS fs;
    FIL file;
    bool valid = false;
    if (f_mount(&fs, "1:", 1) == FR_OK && f_open(&file, "1:/BADGE.BIN", FA_READ) == FR_OK) {
        UINT count = 0;
        uint8_t header[12];
        if (f_size(&file) == BADGE_FB_SIZE + sizeof(header) &&
            f_read(&file, header, sizeof(header), &count) == FR_OK && count == sizeof(header) &&
            f_read(&file, pixels, BADGE_FB_SIZE, &count) == FR_OK)
            valid = image_valid(header, pixels, count);
        if (f_close(&file) != FR_OK) valid = false;
    }
    f_mount(NULL, "1:", 0);
    card_stop();
    return valid;
}
