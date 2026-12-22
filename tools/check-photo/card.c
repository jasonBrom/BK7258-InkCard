/* Exercise the actual firmware as a host build. No panel or TF card needed. */
#include "photo_raster.h"
#include <stdio.h>

static uint8_t album[PHOTO_PACKED], out[48000];
static photo_errors_t errors;

int main(int argc, char **argv)
{
    if (argc != 3) return 1;
    FILE *src = fopen(argv[1], "rb");
    FILE *dst = fopen(argv[2], "wb");
    if (!src || !dst) return 2;
    for (unsigned i = 0; i < 124; i++) {
        if (fread(album, 1, sizeof album, src) != sizeof album) return 3;
        if (!photo_packed_valid(album, sizeof album) || album[12] != i % 4 + 1) return 4;
        photo_source_t photo = {album + 16, 480, 800, 4};
        if (!photo_raster(out, 60, 480, 800, photo, album[12], &errors)) return 5;
        if (fwrite(out, 1, sizeof out, dst) != sizeof out) return 6;
    }
    if (fgetc(src) != EOF || ferror(src)) return 7;
    if (fclose(src) || fclose(dst)) return 8;
    return 0;
}
