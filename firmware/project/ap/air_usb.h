#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "inference.h"

/* Called only by the already paired, authenticated USB transport. */
typedef uint8_t (*air_model_writer)(const uint8_t *data,unsigned size,uint32_t id,uint32_t epoch);
bool air_usb_model_tick(bool idle,bool present,uint32_t epoch,air_model_writer save);
void air_lab_reply(uint8_t data[192],bool ready);
void air_usb_reply(uint8_t data[192],bool ready);
bool air_usb_poll(bool idle,const inference_t *latest);

bool air_usb_demo(bool idle);
/* Aggregate, non-identifying results only. No tag data or axis samples. */
enum {AUX_IDLE, AUX_QUEUED, AUX_RUNNING, AUX_DONE, AUX_CANCEL};
typedef struct {
    uint32_t state,elapsed,flags,samples,misses,errors,mean_mg,peak_dps10,still,moving;
    uint32_t reader[7];
} aux_result_t;
bool air_usb_aux_begin(bool idle);
void air_usb_aux_finish(const aux_result_t *out);
void air_usb_slot_note(unsigned stage,unsigned result);
void air_usb_slot_space(unsigned kind,unsigned quality,uint32_t cached,
                        uint32_t free_count,uint32_t total,uint32_t cluster_bytes);
void air_usb_slot_bytes(unsigned written);
void air_usb_preference(uint32_t previous,unsigned status);
const uint8_t *air_usb_trial_data(void);
/* T1, paired session only. Board and sensor numbers are local aliases. */
typedef struct {
    uint32_t board,sensor,nonce;
    char iso[25],names[4][31];
    uint8_t role,raw_version;
} timed_meta_t;
typedef struct {
    uint32_t raw_crc,label_crc,raw_size,label_size;
    uint8_t status;
} timed_result_t;
void air_usb_metadata(timed_meta_t *meta);
void air_usb_stored(const timed_result_t *result);
void air_usb_setup(inference_t *request);
bool air_usb_lease(void);
void air_usb_record(const inference_t *hp,const hp_wire_t *record);
