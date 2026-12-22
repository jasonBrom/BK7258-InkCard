#pragma once
#include "badge_core.h"
#include "board_pins.h"

typedef enum { ENV_PAGE, CARD_PAGE, VOICE_PAGE, BOOK_PAGE, NOSE_PAGE, STATUS_PAGE, GAME_PAGE, HUB_PAGE, PAGE_COUNT } page_t;
typedef enum { GAS_NO_SAMPLE, GAS_HEATING, GAS_INVALID, GAS_VALID, GAS_EDGE, GAS_COOLING } gas_state_t;
typedef struct {
    bool valid;
    gas_state_t gas;
    int32_t temp_centi;
    uint32_t rh_centi, pressure_pa, gas_ohm;
} reading_t;

typedef struct {
    bool raw, stable;
    uint32_t changed_at;
} key_filter_t;

bool key_pressed(key_filter_t *key, bool pressed, uint32_t now);
page_t navigate(page_t current, unsigned key);
gas_state_t gas_state(bool fresh, bool stable, bool valid);
/* BKG4 stores 16 input luminance levels and a default print method.
 * It is still printed with a standard black / white panel waveform. */
enum { PHOTO_LEGACY=48012, PHOTO_PACKED=192016 };
enum { PRINT_FILE, PRINT_DIFFUSE, PRINT_BAYER, PRINT_ATKINSON, PRINT_INK, PRINT_COUNT };
enum { FRAME_FULL, FRAME_MATTE, FRAME_PRINT, FRAME_NEGATIVE, FRAME_COUNT };
bool photo_packed_valid(const uint8_t *p,unsigned len);
bool image_valid(const uint8_t header[12], const uint8_t *pixels, size_t size);
bool display_power_ok(bool usb, uint16_t mv);
bool scan_power_ok(bool usb, uint16_t mv);
uint32_t remaining_ms(uint32_t now, uint32_t deadline);
typedef struct { bool pending, limited; uint32_t next; } refresh_t;
void refresh_result(refresh_t *r, uint32_t now, bool success);
uint32_t refresh_wait(const refresh_t *r, uint32_t now);
bool can_vote_sleep(bool usb, bool pins_ready, bool rtc_ready, bool unchanged);
