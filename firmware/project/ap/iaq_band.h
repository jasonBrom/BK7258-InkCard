#pragma once
#include <stdint.h>

/* BME690 DS001 table 6, dynamic IAQ only. Localized short UI names.
 * Match the integer shown on the home screen. Never classify sIAQ or AQI. */
static inline unsigned air_grade(unsigned index)
{
    static const uint16_t upper[]={50,100,150,200,250,350};
    unsigned i=0;
    while(i<sizeof upper/sizeof upper[0] && index>upper[i])++i;
    return i;
}
static inline const char *air_label(unsigned index)
{
    static const char *const names[]={"优","良","中","较差","差","很差","极差"};
    return index<=500?names[air_grade(index)]:"--";
}
static inline const char *air_range(unsigned index)
{
    static const char *const ranges[]={"0–50","51–100","101–150","151–200","201–250","251–350","351–500"};
    return index<=500?ranges[air_grade(index)]:"--";
}
