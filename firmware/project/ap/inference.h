#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "hp354.h"
#include "odor_window.h"

/* One external BME690 classification config, 2..4 ordered output channels.
 * No device operation ever loads executable code from the TF card. */
enum { AI_WAIT, AI_ACTIVE, AI_OK, AI_MISSING, AI_FORMAT, AI_CONFIG, AI_PROFILE,
       AI_SENSOR, AI_INCOMPLETE, AI_NO_RESULT, AI_POWER, AI_CANCEL, AI_CAPTURED };
enum { AI_CAPTURE_MAX=60, AI_HALF_HOUR=200, AI_SHORT_CHECK=201 };
static inline uint32_t capture_limit(unsigned goal){
    return goal==AI_HALF_HOUR?1800000u:goal==AI_SHORT_CHECK?45000u:0;
}
enum { AI_NAMES=4, AI_NAME=32, AI_OFFSET=8+AI_NAMES*AI_NAME, AI_LIMIT=2001 };
typedef struct {
    uint32_t id;
    uint16_t score[AI_NAMES]; /* per mille, channel order is the exported model order */
    uint8_t count, best, state, votes, candidate;
    uint8_t capture_goal, capture_tag;
    uint32_t capture_ms;
    uint16_t complete, rejected, usable, reasons[HP_REASONS];
    uint32_t resistance[10];
    bool reference, local, usb_trial, embedded, profile501, offline;
    uint8_t batch_no, batch_total, job_error;
    uint8_t fallback, tf_attempts, gate;
    int error;
    char name[AI_NAMES][AI_NAME];
} inference_t;

bool inference_trial(inference_t *r,uint32_t now,const uint8_t *data,unsigned size);
bool inference_start(inference_t *r,uint32_t ms,bool has_card);
/* Custom path only: use TF first. Explicit reference and capture stay separate. */
uint32_t inference_builtin_id(void);
uint32_t inference_disk_id(void);
bool inference_custom(inference_t *r,uint32_t now,bool has_card,uint32_t prior);
unsigned inference_step(inference_t *r,uint32_t ms);
void inference_stop(inference_t *r,unsigned state);
bool inference_active(void);
/* App task only. Check the exact device parser and BSEC configuration
 * without starting the heater or changing the installed TF file. */
bool inference_probe(const uint8_t *bytes,unsigned size,uint32_t *id);

/* A bounded, USB-only capture does not subscribe to the classifier. */
bool inference_collect(inference_t *r,uint32_t ms);
const hp_wire_t *inference_record(void);
