#pragma once
#include "terminal.h"

enum { GRAY_OFF, GRAY_PURE, GRAY_SMOOTH, GRAY_COUNT };
enum { COVER_SOFT, COVER_INK, COVER_PURE, COVER_SMOOTH, COVER_COUNT };
enum { KEY_DIRECTION, KEY_HOLD, KEY_SETTINGS_COUNT };
enum { IDLE_OFF, IDLE_5, IDLE_15, IDLE_30, IDLE_60, IDLE_120, IDLE_COUNT };
enum { HOLD_NORMAL, HOLD_SHORT, HOLD_LONG, HOLD_COUNT };
/* Zero follows the system. 1..5 are the explicit file/mono treatments,
 * followed by the two four-level modes. GC16 is never a stored preset. */
enum { PHOTO_SYSTEM, PHOTO_FILE, PHOTO_FLOW, PHOTO_GRID, PHOTO_GRAIN,
       PHOTO_INK, PHOTO_PURE, PHOTO_SMOOTH, PHOTO_COUNT };

typedef struct {
    uint8_t full, idle, image, reverse;
    uint8_t hold, style, photo, reserved;
} panel_prefs_t;

enum { PANEL_FULL, PANEL_INTERVAL, PANEL_IMAGE, PANEL_DIRECTION, PANEL_HOLD,
       PANEL_STYLE, PANEL_PHOTO, PANEL_FIELDS };
_Static_assert(sizeof(panel_prefs_t)==PANEL_FIELDS+1,"panel settings layout");

static inline unsigned panel_hold_ms(unsigned kind)
{
    return kind==HOLD_SHORT?600u:kind==HOLD_LONG?1100u:800u;
}
static inline unsigned panel_idle_minutes(unsigned mode)
{
    static const uint8_t minutes[IDLE_COUNT]={0,5,15,30,60,120};
    return mode<IDLE_COUNT?minutes[mode]:0u;
}
static inline bool panel_valid(const panel_prefs_t *p)
{
    return p->full<2 && p->idle<IDLE_COUNT && p->image<COVER_COUNT &&
           p->reverse<2 && p->hold<HOLD_COUNT && p->style<FRAME_COUNT &&
           p->photo<PHOTO_COUNT && !p->reserved;
}
static inline uint8_t panel_photo(unsigned image,unsigned photo)
{
    if(photo)return (uint8_t)photo;
    if(image==COVER_PURE)return PHOTO_PURE;
    if(image==COVER_SMOOTH)return PHOTO_SMOOTH;
    if(image==COVER_INK)return PHOTO_INK;
    return PHOTO_FLOW;
}
