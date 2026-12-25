#pragma once
#include "terminal.h"
void board_output(unsigned pin, bool high);
void board_input(unsigned pin);
bool board_level(unsigned pin);
bool card_present(void);
uint32_t card_change_count(void);
bool card_start(void);
bool card_meter_start(void);
bool card_meter_active(void);
void card_meter_stop(void);
uint32_t card_meter_poll(bool allow);
/* Snapshot of the last completed card start. No GPIO access. */
bool card_no_reply(void);
bool card_sync(void);
void card_stop(void);
void board_beep(void);
void board_light_test(void);
void sensors_start(void);
reading_t sensors_sample(void);
uint16_t battery_read(void);
void battery_report(void);
bool imu_read(int16_t axes[6]);
bool imu_stream_begin(void);
bool imu_stream_end(void);
int imu_stream_next(int16_t axes[6]);
bool nfc_uid(uint8_t uid[7]);
int storage_append(const char *line);
int storage_air2(const char *line);
bool storage_image(uint8_t *pixels);
enum {EPD_BURST=1u, EPD_RAPID=2u, EPD_PLAY=4u, EPD_CLEAN=8u, EPD_SPRITES=16u, EPD_GEAR_SHIFT=5u, EPD_STREAM=256u, EPD_USB_CACHE=512u, EPD_USB_READ=1024u, EPD_LIGHT=2048u,
      EPD_AWAKE_READ=4096u, EPD_AWAKE_CHAT=8192u, EPD_DEPTH=16384u, EPD_PHASE=32768u,
      EPD_PHOTO_INDEX=65536u, EPD_PHOTO_FULL=131072u, EPD_RETURN=262144u, EPD_BASE_PASS=524288u,
      EPD_SENSOR=1048576u,
      /* Only the idle home scheduler may grant predictive maintenance. */
      EPD_PASSIVE=2097152u, EPD_PROSE=4194304u,
      /* PURGE is a separate confirmed operation. DWELL may only promote
       * an eligible content change to one ordinary factory full. */
      EPD_PURGE=8388608u, EPD_DWELL=16777216u};
/* Successful visible activations only. Excludes LUT loads and no-ops. */
uint64_t epd_drive_ms(uint32_t *activations);
bool epd_last_full(void);
bool epd_last_rapid(void);
bool epd_motion_pending(void);
bool epd_last_continuation(void);
uint32_t epd_clean_wait(uint32_t now);
uint32_t epd_air_wait(uint32_t now);
bool epd_air_care(uint32_t now);
bool epd_present(const uint8_t *pixels,unsigned policy);
/* Optional same-task poll during factory BUSY. Never draw from the poll. */
typedef void (*epd_idle_fn)(uint32_t now,bool driving);
uint32_t epd_base_wait(uint32_t now);
bool epd_base_poll(uint32_t now,bool allow,epd_idle_fn poll);
/* Fresh UI canvas. EPD_SENSOR may reposition it in place, so render
 * again before the next call, including after a failed transfer. */
bool epd_present_poll(uint8_t *pixels,unsigned policy,epd_idle_fn poll);
/* Static EPD0426A02 images only. Two 480x800 planes, white = 11. */
bool epd_gray_available(void);
struct ink_gc16;
/* Explicit, one-off stills on USB only. A completed request never
 * becomes a persistent display policy or an automatic slide show. */
bool epd_present_gc16_poll(const uint8_t *high,const uint8_t *low,struct ink_gc16 *extra,bool with_baseline,epd_idle_fn poll);
bool epd_present_gray_poll(const uint8_t *high,const uint8_t *low,bool force,epd_idle_fn poll);
uint32_t epd_service(uint32_t now,bool stop);
/* UI task only. One short USB gallery/reader RAM stripe at most. */
uint32_t epd_idle_sync(uint32_t now);
uint32_t epd_before_wait(uint32_t now,bool allow_awake_cache);
bool epd_update(const uint8_t *pixels);
