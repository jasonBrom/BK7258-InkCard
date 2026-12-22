#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Options are applied only after explicit local confirmation.
 * Zero keeps the usual interactive mode, with temperature, humidity
 * and IAQ as the only values shared with the assistant. */
enum {
    ASSIST_PRESS=1u, ASSIST_LIGHT=2u, ASSIST_SINGLE=4u, ASSIST_MUTE=8u,
    ASSIST_EXTRA=16u, ASSIST_PRIVATE=32u, ASSIST_DATA=48u,
    ASSIST_RESTRICTED=ASSIST_PRESS|ASSIST_LIGHT|ASSIST_SINGLE|ASSIST_MUTE|ASSIST_PRIVATE
};
unsigned voice_options(void);
bool voice_options_fault(void);
bool voice_options_save(unsigned options);
/* No strings, identity or networking fields cross this boundary. */
typedef struct {
    bool allow,valid,held;
    bool iaq,stationary,tvoc,match,post_scan,thermal_tail;
    bool altitude;
    int32_t temp100,height10;
    uint32_t rh100,pa,index10,static10,ppb;
    uint32_t sampled,match_time,altitude_reference;
    uint16_t sulfur10;
    unsigned confidence;
} voice_environment_t;
/* A receipt for the most recent successful sensor reply in this turn.
 * Store the rounded fields on the wire. Do not reread changing samples. */
typedef struct {
    bool valid,held,smoothed;
    int16_t temp10;
    uint16_t rh10,index10,age_s;
} voice_receipt_t;
bool voice_receipt(voice_receipt_t *out);
/* Four local categories plus latency after the last packet was sent.
 * The UI may miss a short activity during an EPD scan. Retain no tool
 * names, arguments, hidden text or remote output in this summary. */
typedef struct {
    unsigned tools;
    uint32_t first_ms;
    bool first;
} voice_turn_t;
voice_turn_t voice_turn_info(void);
enum {
    CHAT_IDLE, CHAT_LINK, CHAT_SENDING, CHAT_WAIT, CHAT_REASON,
    CHAT_WEATHER, CHAT_SEARCH, CHAT_TOOLS, CHAT_ENV, CHAT_REPLY, CHAT_AUDIO
};
unsigned voice_progress(void);
uint32_t voice_revision(void);
void voice_offer_environment(const voice_environment_t *data);
