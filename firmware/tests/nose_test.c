/* Host fixtures exercise the real state machine and classifier. These artificial
 * resistances are deliberately unlike a calibration data set. */
#include "nose.h"
#include "gas_quality.h"
#include "storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t slots[2][592];
static int sizes[2] = {-1, -1};
static bool card = true, interrupt_write, corrupt_readback;
static bool sensor_active, begin_fails, drift, clean;
static int polls, point, failed_samples;
static const uint32_t *profile;
static const uint32_t inputs[][4] = {
    {240000, 222000, 180000, 161000},
    {61000, 52000, 47000, 43400},
    {192000, 153000, 100000, 84000},
    {18000, 900000, 25000, 99999}
};

static unsigned exported;
bool storage_add(const char *file,const void *data,unsigned n)
{
    assert(!strcmp(file,"NOSE.CSV") && n>24 && n<232);
    const char *p=data;
    assert(p[n-1]=='\n' && p[n-2]=='\r');
    int fields=1;
    for(unsigned i=0;i<n;i++) if(p[i]==',') fields++;
    assert(fields==20);
    exported++;
    return card;
}
static int index_of(const char *name)
{
    if (strcmp(name, "NOSE0.BIN") == 0) return 0;
    assert(strcmp(name, "NOSE1.BIN") == 0);
    return 1;
}

int storage_size(const char *name)
{
    return card ? sizes[index_of(name)] : -2;
}

bool storage_read(const char *name, void *data, unsigned length)
{
    int i = index_of(name);
    if (!card || sizes[i] != (int)length) return false;
    memcpy(data, slots[i], length);
    return true;
}

bool storage_write(const char *name, const void *data, unsigned length)
{
    int i = index_of(name);
    assert(length == sizeof(slots[i]));
    if (!card) return false;
    sizes[i] = interrupt_write ? (int)length / 2 : (int)length;
    memcpy(slots[i], data, (size_t)sizes[i]);
    if (corrupt_readback) slots[i][40] ^= 1;
    return !interrupt_write;
}

bool nose_sensor_begin(uint16_t temperature)
{
    static const uint16_t expected[] = {220, 260, 300, 350};
    assert(!sensor_active && temperature == expected[point % 4]);
    if (begin_fails) return false;
    sensor_active = true;
    polls = 0;
    return true;
}

int nose_sensor_poll(uint32_t *ohms)
{
    assert(sensor_active);
    if (polls++ == 0) return 0;
    sensor_active = false;
    if (failed_samples > 0) {
        failed_samples--;
        return -1;
    }
    /* The first round is conditioning. One later round has an outlier. */
    *ohms = point < 4 ? 999999 : profile[point % 4];
    if (drift) *ohms *= (point/4)%2+1;
    else if (!clean && point == 10) *ohms *= 4;
    point++;
    return 1;
}

void nose_sensor_cancel(void) { sensor_active = false; }

static void sweep(int label, int input, int expected_state)
{
    point = 0;
    profile = inputs[input];
    assert(nose_start(label));
    assert(!nose_start(label));
    assert(nose_progress() == 0 && nose_result() == -1);
    int limit = 80;
    while (nose_state() == NOSE_RUNNING) {
        int before = nose_progress();
        assert(limit-- > 0);
        nose_step();
        assert(nose_progress() >= before && nose_progress() <= 100);
    }
    assert(!sensor_active);
    assert(nose_state() == expected_state);
    if (expected_state != NOSE_SENSOR_ERROR) {
        assert(point == (clean ? 16 : 24) && nose_progress() == 100);
        unsigned previous=exported;
        assert(nose_export(12345)==card);
        assert(exported==previous+1);
        for (unsigned i = 0; i < 4; i++) assert(nose_ohms(i) == inputs[input][i]);
        assert(nose_ohms(4) == 0);
    }
    if (expected_state != NOSE_MATCH) assert(nose_result() == -1);
}

int main(void)
{
    nose_init();
    assert(nose_state() == NOSE_IDLE);
    for (unsigned i = 0; i < 4; i++) assert(nose_ohms(i) == 0);
    assert(!nose_start(-2) && !nose_start(3));
    assert(!nose_start(NOSE_IDENTIFY) && nose_state() == NOSE_NEED_DATA);
    assert(nose_start(0));
    nose_cancel();
    assert(nose_state() == NOSE_CANCELLED && !sensor_active && nose_count(0) == 0);
    begin_fails = true;
    assert(!nose_start(0) && nose_state() == NOSE_SENSOR_ERROR);
    begin_fails = false;
    failed_samples = 3;
    sweep(0, 0, NOSE_SENSOR_ERROR);
    assert(nose_count(0) == 0);
    drift=true;
    point=0;
    assert(nose_start(0));
    for(unsigned i=0;i<2*GAS_NOSE_MAX_ROUNDS*4;i++)nose_step();
    assert(nose_state()==NOSE_UNSTABLE && !sensor_active && nose_progress()<100);
    assert(!nose_export(1) && nose_count(0)==0 && sizes[0]==-1 && sizes[1]==-1);
    drift=false;
    failed_samples = 2;
    for (int i = 0; i < NOSE_CLASSES; i++) {
        for (int k = 0; k < NOSE_MIN_SAMPLES; k++) {
            assert(!nose_start(NOSE_IDENTIFY) && nose_state() == NOSE_NEED_DATA);
            sweep(i, i, NOSE_SAVED);
            nose_init();
            assert(nose_count(i) == k + 1);
        }
    }
    for (int i = 0; i < NOSE_CLASSES; i++) {
        sweep(NOSE_IDENTIFY, i, NOSE_MATCH);
        assert(nose_result() == i);
    }
    clean=true;
    sweep(NOSE_IDENTIFY, 3, NOSE_UNKNOWN);
    interrupt_write = true;
    sweep(0, 0, NOSE_STORAGE_ERROR);
    interrupt_write = false;
    nose_init();
    assert(nose_count(0) == NOSE_MIN_SAMPLES);
    corrupt_readback = true;
    sweep(0, 0, NOSE_STORAGE_ERROR);
    corrupt_readback = false;
    nose_init();
    assert(nose_count(0) == NOSE_MIN_SAMPLES);
    point = 0;
    assert(nose_start(1));
    card = false;
    for (int i = 0; i < 32; i++) nose_step();
    assert(nose_state() == NOSE_STORAGE_ERROR);
    assert(!nose_start(1) && nose_state() == NOSE_STORAGE_ERROR);
    card = true;
    nose_init();
    assert(nose_count(1) == NOSE_MIN_SAMPLES);
    /* Two identical classes must not yield a spurious recognition. */
    for (int i = 0; i <= NOSE_MAX_SAMPLES; i++) sweep(1, 0, NOSE_SAVED);
    assert(nose_count(1) == NOSE_MAX_SAMPLES);
    sweep(NOSE_IDENTIFY, 0, NOSE_UNKNOWN);
    slots[0][10] ^= 0x10;
    slots[1][10] ^= 0x10;
    assert(!nose_start(0) && nose_state() == NOSE_STORAGE_ERROR);
    puts("PASS nose: bounded instability, clean and outlier windows, heater sequence, retries, cancellation, median, training, rejection, TF recovery");
    return 0;
}
