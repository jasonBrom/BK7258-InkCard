#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    NOSE_IDLE, NOSE_RUNNING, NOSE_SAVED, NOSE_MATCH, NOSE_UNKNOWN,
    NOSE_NEED_DATA, NOSE_SENSOR_ERROR, NOSE_STORAGE_ERROR, NOSE_CANCELLED, NOSE_UNSTABLE
};
enum {
    NOSE_IDENTIFY = -1, NOSE_BACKGROUND = 0, NOSE_COFFEE, NOSE_TEA,
    NOSE_CLASSES = 3, NOSE_MIN_SAMPLES = 3, NOSE_MAX_SAMPLES = 24
};

/* Single owner: call from the main UI task. Only NOSE_MATCH has a result. */
void nose_init(void);
bool nose_start(int label);
void nose_step(void);
void nose_cancel(void);
bool nose_export(uint32_t uptime);
int nose_state(void);
int nose_progress(void);
int nose_result(void);
int nose_count(int label);
/* Last complete sweep in ohms, indexed by 220, 260, 300 and 350 °C. */
uint32_t nose_ohms(unsigned index);

/* BME690 forced-mode acquisition port. Poll returns pending (0), a valid
 * sample (1) or an error (-1). A cancellation releases the heater. */
bool nose_sensor_begin(uint16_t temperature);
int nose_sensor_poll(uint32_t *ohms);
void nose_sensor_cancel(void);
