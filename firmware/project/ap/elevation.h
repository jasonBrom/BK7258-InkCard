#pragma once
#include "terminal.h"

enum { HEIGHT_STANDARD, HEIGHT_LOCAL, HEIGHT_QNH };
enum { IMU_IDLE, IMU_SEARCH, IMU_STILL, IMU_MOVING, IMU_LOST };
enum { HEIGHT_STEPS=5 };
enum { HEIGHT_HISTORY=40, FIX_STILL=5, FIX_BARO=7 };
enum { FIX_NONE, FIX_ZERO, FIX_LOCAL };
enum { FIX_READY, FIX_SAMPLING, FIX_UNSTEADY, FIX_SUCCESS, FIX_TIMEOUT, FIX_REJECTED, FIX_CANCELLED };
typedef struct {
    uint32_t started, last, finished, raw[FIX_BARO];
    int32_t target10;
    unsigned kind, status, count, goal, spread;
} height_fix_t;
typedef struct {
    float pressure,zero_pa,scale_m,reference,raw_prior;
    float local_pa,local_scale,latest_scale;
    int32_t height10,delta10,local_height10;
    uint32_t serial,observed,reference_at,imu_at,moved_at;
    uint32_t imu_due,baro_due;
    /* Short local stability window, never persisted as an IMU bias. */
    int16_t still_anchor[6];
    uint32_t still_since;
    unsigned still_count;
    bool offset_still,force_motion;
    uint32_t force_at;
    float recent_change;
    uint32_t track[7];
    unsigned tracked;
    int line_direction;
    unsigned reference_type,accepted,quiet_frames,imu_mode,imu_errors;
    bool running,sampled,suspect,had_motion,has_imu,chart,reference_old;
    uint8_t step_index;
    int32_t history[HEIGHT_HISTORY];
    unsigned count,cursor;
    int32_t edit_value;
    height_fix_t fix;
} elevation_t;
void height_reset(elevation_t *s);
bool height_fix_begin(elevation_t *s,unsigned kind,int32_t target10,uint32_t now);
bool height_fix_tick(elevation_t *s,uint32_t now);
void height_fix_cancel(elevation_t *s,uint32_t now);
void height_axes(elevation_t *s,const int16_t *axes,uint32_t now);
unsigned height_spread(const elevation_t *s);
bool height_sample(elevation_t *s,reading_t env,uint32_t when,uint32_t serial);
bool height_fresh(const elevation_t *s,uint32_t now);
bool height_reference(elevation_t *s,unsigned type,int32_t value,uint32_t now);
bool height_zero(elevation_t *s,reading_t env,uint32_t now);
bool height_calibrated(const elevation_t *s,uint32_t now);
int32_t height_absolute(float pa,float p0);
int32_t height_estimate(const elevation_t *s,reading_t endpoint);
