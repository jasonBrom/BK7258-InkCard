/* Exercise the actual firmware as a host build. No panel or TF card needed. */
#include "gray_raster.h"
#include <stdio.h>

static uint8_t album[PHOTO_PACKED], out[48000];
static photo_errors_t errors;

int main(int argc, char **argv)
{
    /* Four paths for a single test card. The full suite also takes
       three paths for the original and two monochrome controls. */
    const bool single = argc == 5;
    if (!single && argc != 8) return 1;
    FILE *src = fopen(argv[1], "rb");
    FILE *dst = fopen(argv[2], "wb");
    FILE *planes = fopen(argv[argc-2], "wb");
    FILE *deep = fopen(argv[argc-1], "wb");
    static gray_job_t job;
    static ink_gc16_t fine;
    if (!src || !dst || !planes || !deep) return 2;
    for (unsigned i = 0; i < (single ? 1u : 124u); i++) {
        if (fread(album, 1, sizeof album, src) != sizeof album) return 3;
        if (!photo_packed_valid(album, sizeof album) || album[12] != i % 4 + 1) return 4;
        photo_source_t photo = {album + 16, 480, 800, 4};
        if (!photo_raster(out, 60, 480, 800, photo, album[12], &errors)) return 5;
        if (fwrite(out, 1, sizeof out, dst) != sizeof out) return 6;
        /* All four black-and-white print choices store the same brightness.
         * Compare both full-screen four-level modes and the one-shot trial. */
        if (i % 4 == 0) for (unsigned smooth = 0; smooth < 2; smooth++) {
            memset(&job, 0, sizeof job);
            if (!gray_image(&job, out, 0, 0, 480, 800, &photo, NULL, smooth, false)) return 14;
            gray_finish(&job, out);
            if (fwrite(out, 1, sizeof out, planes) != sizeof out ||
                fwrite(job.low, 1, sizeof job.low, planes) != sizeof job.low) return 15;
        }
        if (i % 4 == 0) {
            memset(&job, 0, sizeof job);
            job.extra = &fine;
            if (!gray_image(&job, out, 0, 0, 480, 800, &photo, NULL, false, false)) return 16;
            gray_finish(&job, out);
            if (fwrite(out, 1, sizeof out, deep) != sizeof out ||
                fwrite(job.low, 1, sizeof job.low, deep) != sizeof job.low ||
                fwrite(fine.fine, 1, sizeof fine.fine, deep) != sizeof fine.fine) return 17;
        }
    }
    if (fgetc(src) != EOF || ferror(src)) return 7;
    if (fclose(src) || fclose(dst) || fclose(planes) || fclose(deep)) return 8;
    if (single) return 0;
    FILE *raw = fopen(argv[3], "rb");
    FILE *bits = fopen(argv[4], "wb");
    static uint8_t source[480*800];
    if (!raw || !bits || fread(source, 1, sizeof source, raw) != sizeof source) return 9;
    photo_source_t gray = {source, 480, 800, 8};
    if (!photo_raster(out, 60, 480, 800, gray, PRINT_DIFFUSE, &errors)) return 10;
    if (fwrite(out, 1, sizeof out, bits) != sizeof out || fclose(bits) || fclose(raw)) return 11;
    /* Control for the same panel code with pre-4.0.23 nearest-level input.
       Regenerating from the original can recover tones that reprinting an
       existing file cannot. Keep the renderer and the source fixed. */
    for (unsigned i = 0; i < sizeof source; i += 2)
        album[i/2] = (uint8_t)(((source[i]+8)/17 << 4) | (source[i+1]+8)/17);
    photo_source_t nearest = {album, 480, 800, 4};
    if (!photo_raster(out, 60, 480, 800, nearest, PRINT_DIFFUSE, &errors)) return 12;
    FILE *control = fopen(argv[5], "wb");
    if (!control || fwrite(out, 1, sizeof out, control) != sizeof out || fclose(control)) return 13;
    return 0;
}
