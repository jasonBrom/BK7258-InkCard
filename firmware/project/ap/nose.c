/* BME690 odour patterns. Labels are taught on this device, never prefilled.
 * Resistances are not a gas concentration or an air quality index. */
#include "nose.h"
#include "badge_core.h"
#include "storage.h"
#include "gas_quality.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { POINTS = 4, ROUNDS = 4, STEPS = ROUNDS * POINTS, MAX_RETRIES = 2 };
static const uint16_t heaters[POINTS] = {220, 260, 300, 350};
static const char *const files[] = {"NOSE0.BIN", "NOSE1.BIN"};

typedef struct {
    uint16_t log_r[POINTS]; /* log2(ohms), Q8.8, ascending heater temperature */
} feature_t;

typedef struct {
    uint32_t magic, generation;
    uint8_t count[NOSE_CLASSES], reserved;
    feature_t samples[NOSE_CLASSES][NOSE_MAX_SAMPLES];
    uint32_t crc;
} model_t;

/* Little-endian NS01 fixes the heater schedule, feature format and labels. */
#define MODEL_MAGIC UINT32_C(0x3130534e)
_Static_assert(sizeof(model_t) == 592, "Unexpected training file layout");

static model_t model;
static int active_slot;
static int state, target, answer = -1;
static unsigned completed, retries, cycles;
static uint32_t rounds[ROUNDS - 1][POINTS];
static uint32_t fingerprint[POINTS], raw[STEPS];

static uint32_t checksum(const model_t *m)
{
    return badge_crc32(m, offsetof(model_t, crc));
}

static bool valid_model(const model_t *m)
{
    if (m->magic != MODEL_MAGIC || m->crc != checksum(m)) return false;
    for (int label = 0; label < NOSE_CLASSES; label++) {
        if (m->count[label] > NOSE_MAX_SAMPLES) return false;
        for (int i = 0; i < m->count[label]; i++)
            for (int p = 0; p < POINTS; p++)
                if (m->samples[label][i].log_r[p] > 27 * 256) return false;
    }
    return true;
}

/* Read errors are different from a new card. An invalid, interrupted write
 * can be ignored only when another intact generation is available. */
static bool load_model(model_t *out, int *slot)
{
    model_t candidate;
    bool present = false;
    *slot = -1;
    memset(out, 0, sizeof(*out));
    out->magic = MODEL_MAGIC;
    for (int i = 0; i < 2; i++) {
        int size = storage_size(files[i]);
        if (size == -1) continue;
        if (size < 0) return false;
        present = true;
        if (size != (int)sizeof(candidate)) continue;
        if (!storage_read(files[i], &candidate, sizeof(candidate))) return false;
        if (valid_model(&candidate) &&
            (*slot < 0 || (int32_t)(candidate.generation - out->generation) > 0)) {
            *out = candidate;
            *slot = i;
        }
    }
    return !present || *slot >= 0;
}

static bool save_sample(const feature_t *feature)
{
    model_t next;
    int slot;
    /* Revalidate after the sweep in case the TF card was removed or changed. */
    if (!load_model(&next, &slot) || slot != active_slot ||
        memcmp(&next, &model, sizeof(next)) != 0) return false;

    feature_t *samples = next.samples[target];
    if (next.count[target] == NOSE_MAX_SAMPLES)
        memmove(samples, samples + 1, (NOSE_MAX_SAMPLES - 1) * sizeof(*samples));
    else
        next.count[target]++;
    samples[next.count[target] - 1] = *feature;
    next.generation++;
    next.crc = checksum(&next);
    int destination = active_slot == 0 ? 1 : 0;
    model_t check;
    if (!storage_write(files[destination], &next, sizeof(next)) ||
        !storage_read(files[destination], &check, sizeof(check)) ||
        memcmp(&check, &next, sizeof(check)) != 0) return false;
    model = next;
    active_slot = destination;
    return true;
}

/* Integer binary logarithm. Keep a normalized mantissa in [1,2) as Q1.15,
 * then extract each fractional bit by squaring. Inputs must be positive. */
static uint16_t log_resistance(uint32_t ohms)
{
    unsigned exponent = 0;
    for (uint32_t n = ohms; n > 1; n >>= 1) exponent++;
    uint32_t mantissa = exponent > 15 ? ohms >> (exponent - 15) : ohms << (15 - exponent);
    uint16_t value = (uint16_t)(exponent * 256);
    for (unsigned bit = 128; bit; bit >>= 1) {
        mantissa = (mantissa * mantissa) >> 15;
        if (mantissa >= 65536) {
            mantissa >>= 1;
            value |= bit;
        }
    }
    return value;
}

static feature_t median_profile(void)
{
    feature_t result;
    for (int p = 0; p < POINTS; p++) {
        uint32_t a = rounds[0][p], b = rounds[1][p], c = rounds[2][p];
        uint32_t low = a < b ? a : b;
        uint32_t high = a > b ? a : b;
        fingerprint[p] = c < low ? low : (c > high ? high : c);
        result.log_r[p] = log_resistance(fingerprint[p]);
    }
    return result;
}

/* A common shift in log resistance (e.g. concentration drift) has a smaller
 * weight than a change in the four-point response shape. */
static uint32_t distance(const feature_t *left, const feature_t *right)
{
    int delta[POINTS], offset = 0;
    for (int p = 0; p < POINTS; p++) {
        delta[p] = (int)left->log_r[p] - right->log_r[p];
        offset += delta[p];
    }
    offset /= POINTS;
    uint32_t sum = (uint32_t)(offset * offset);
    for (int p = 0; p < POINTS; p++) {
        int residual = delta[p] - offset;
        sum += (uint32_t)(residual * residual);
    }
    return sum;
}

static int classify(const model_t *m, const feature_t *feature)
{
    uint32_t best = UINT32_MAX, second = UINT32_MAX, radius = 0;
    int nearest = -1;
    for (int label = 0; label < NOSE_CLASSES; label++) {
        unsigned count = m->count[label];
        if (count < NOSE_MIN_SAMPLES) return -1;
        const feature_t *samples = m->samples[label];
        feature_t center;
        for (int p = 0; p < POINTS; p++) {
            uint32_t sum = 0;
            for (unsigned i = 0; i < count; i++) sum += samples[i].log_r[p];
            center.log_r[p] = (uint16_t)((sum + count / 2) / count);
        }
        uint32_t d = distance(feature, &center);
        if (d < best) {
            second = best;
            best = d;
            nearest = label;
            uint64_t spread = 0;
            for (unsigned i = 0; i < count; i++) spread += distance(&samples[i], &center);
            /* Provisional open-set gates, not a calibrated probability. */
            uint64_t limit = 4 * spread / count + 48 * 48;
            radius = limit > 160 * 160 ? 160 * 160 : (uint32_t)limit;
        } else if (d < second) {
            second = d;
        }
    }
    /* Reject both distant patterns and ties/near ties between trained classes. */
    if (best > radius || 2 * best + 16 * 16 >= second) return -1;
    return nearest;
}

void nose_init(void)
{
    if (state == NOSE_RUNNING) nose_sensor_cancel();
    answer = -1;
    completed = cycles = 0;
    state = load_model(&model, &active_slot) ? NOSE_IDLE : NOSE_STORAGE_ERROR;
    if (state == NOSE_STORAGE_ERROR) memset(&model, 0, sizeof(model));
}

static bool begin_point(void)
{
    if (nose_sensor_begin(heaters[completed % POINTS])) return true;
    state = NOSE_SENSOR_ERROR;
    return false;
}

bool nose_start(int label)
{
    if (state == NOSE_RUNNING || label < NOSE_IDENTIFY || label >= NOSE_CLASSES)
        return false;
    nose_init();
    if (state == NOSE_STORAGE_ERROR) return false;
    if (label == NOSE_IDENTIFY) {
        for (int i = 0; i < NOSE_CLASSES; i++) {
            if (model.count[i] < NOSE_MIN_SAMPLES) {
                state = NOSE_NEED_DATA;
                return false;
            }
        }
    }
    target = label;
    retries = 0;
    state = NOSE_RUNNING;
    return begin_point();
}

void nose_step(void)
{
    if (state != NOSE_RUNNING) return;
    uint32_t ohms = 0;
    int poll = nose_sensor_poll(&ohms);
    if (poll == 0) return;
    if (poll < 0 || ohms == 0 || ohms > 110000000) {
        if (++retries > MAX_RETRIES)
            state = NOSE_SENSOR_ERROR;
        else
            begin_point();
        return;
    }
    retries = 0;
    /* Keep the last four complete rounds so CSV layout and the training
     * model stay compatible. Every retained set point is preceded by the
     * same temperature sequence, irrespective of the last ambient sample. */
    raw[completed] = ohms;
    if (completed >= POINTS)
        rounds[completed / POINTS - 1][completed % POINTS] = ohms;
    if (++completed < STEPS) {
        begin_point();
        return;
    }
    cycles++;
    bool stable=true;
    for (unsigned i=0; i<POINTS; ++i) {
        uint32_t med;
        if (!gas_consistent(rounds[0][i],rounds[1][i],rounds[2][i],&med)) stable=false;
    }
    if (!stable) {
        if (cycles>=GAS_NOSE_MAX_ROUNDS-ROUNDS+1) {
            completed=0;
            state=NOSE_UNSTABLE;
            return;
        }
        memmove(raw,raw+POINTS,(STEPS-POINTS)*sizeof(raw[0]));
        memmove(rounds,rounds+1, (ROUNDS-2)*sizeof(rounds[0]));
        completed=STEPS-POINTS;
        begin_point();
        return;
    }
    feature_t feature = median_profile();
    if (target == NOSE_IDENTIFY) {
        answer = classify(&model, &feature);
        state = answer < 0 ? NOSE_UNKNOWN : NOSE_MATCH;
    } else {
        state = save_sample(&feature) ? NOSE_SAVED : NOSE_STORAGE_ERROR;
    }
}

void nose_cancel(void)
{
    if (state == NOSE_RUNNING) {
        nose_sensor_cancel();
        state = NOSE_CANCELLED;
    }
}

int nose_state(void) { return state; }
int nose_progress(void)
{
    if(completed==STEPS)return 100;
    unsigned measured=completed+cycles*POINTS;
    return (int)(measured*100/(GAS_NOSE_MAX_ROUNDS*POINTS));
}
int nose_result(void) { return answer; }
uint32_t nose_ohms(unsigned index)
{
    return index < POINTS ? fingerprint[index] : 0;
}

bool nose_export(uint32_t uptime)
{
    if (completed!=STEPS) return false;
    char line[232];
    int used=snprintf(line,sizeof line,"%lu,%d,%d,%d",(unsigned long)uptime,target,answer,state);
    for (int i=0;i<STEPS;i++) {
        if (used<0 || used>=(int)sizeof line-14) return false;
        int n=snprintf(line+used,sizeof line-used,",%lu",(unsigned long)raw[i]);
        if (n<=0 || n>10) return false;
        used+=n;
    }
    line[used++]='\r'; line[used++]='\n';
    return storage_add("NOSE.CSV",line,(unsigned)used);
}

int nose_count(int label)
{
    return label >= 0 && label < NOSE_CLASSES ? model.count[label] : 0;
}
