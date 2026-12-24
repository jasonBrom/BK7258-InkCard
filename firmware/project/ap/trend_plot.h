#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Keep the extent of the real samples separate from the visible scale.
 * Ages are unsigned differences in milliseconds, valid across tick rollover.
 * Height uses the same geometry with a sample index instead of time. */
typedef struct {
    uint32_t oldest, latest;
    int32_t low, high;
    unsigned count;
} trend_extent_t;

static inline void trend_include(trend_extent_t *t,uint32_t age,int32_t value)
{
    if(!t->count || age>t->oldest)t->oldest=age;
    if(!t->count || age<t->latest)t->latest=age;
    if(!t->count || value<t->low)t->low=value;
    if(!t->count || value>t->high)t->high=value;
    t->count++;
}

static inline int trend_x(const trend_extent_t *t,uint32_t age,int left,int right)
{
    uint32_t span=t->oldest-t->latest;
    if(!span)return (left+right)/2;
    if(age>=t->oldest)return left;
    if(age<=t->latest)return right;
    return left+(int)(((uint64_t)(t->oldest-age)*(right-left)+span/2)/span);
}

static inline int trend_y(const trend_extent_t *t,int32_t value,int32_t minimum,int mid,int radius)
{
    int64_t span=(int64_t)t->high-t->low;
    if(!span)return mid;
    if(span<minimum)span=minimum;
    int64_t dy=((int64_t)value*2-t->low-t->high)*radius;
    return mid-(int)((dy+(dy<0?-span/2:span/2))/span);
}

/* An extra half-interval tolerates scheduling jitter without bridging a missing slot. */
static inline bool trend_join(uint32_t previous,uint32_t age,uint32_t cadence)
{
    return previous>age && previous-age<cadence+cadence/2;
}
