#include "terminal.h"
#include <string.h>

bool key_pressed(key_filter_t *key, bool pressed, uint32_t now)
{
    if (pressed != key->raw) {
        key->raw = pressed;
        key->changed_at = now;
    }
    if (key->raw != key->stable && now - key->changed_at >= 30) {
        key->stable = key->raw;
        return key->stable;
    }
    return false;
}

page_t navigate(page_t current, unsigned key)
{
    if (key == PIN_KEY) return ENV_PAGE;
    static const page_t order[]={ENV_PAGE,CARD_PAGE,VOICE_PAGE,BOOK_PAGE,HUB_PAGE};
    enum { N=sizeof order/sizeof *order };
    for(unsigned i=0;i<N;i++)if(order[i]==current){
        if(key==PIN_LEFT)return order[(i+N-1)%N];
        if(key==PIN_RIGHT)return order[(i+1)%N];
    }
    return current;
}

gas_state_t gas_state(bool fresh, bool stable, bool valid)
{
    if (!fresh) return GAS_NO_SAMPLE;
    if (!stable) return GAS_HEATING;
    return valid ? GAS_VALID : GAS_INVALID;
}

bool photo_packed_valid(const uint8_t *p,unsigned len)
{
    if(!p || len!=PHOTO_PACKED || memcmp(p,"BKG4\xe0\x01\x20\x03",8) ||
       !p[12] || p[12]>=PRINT_COUNT || p[13] || p[14] || p[15])return false;
    uint32_t crc=(uint32_t)p[8]|((uint32_t)p[9]<<8)|((uint32_t)p[10]<<16)|((uint32_t)p[11]<<24);
    return badge_crc32(p+12,len-12)==crc;
}
bool image_valid(const uint8_t header[12], const uint8_t *pixels, size_t size)
{
    const uint8_t magic[] = {'B','K','G','1',0xE0,1,0x20,3};
    if (size != BADGE_FB_SIZE || memcmp(header, magic, sizeof(magic))) return false;
    uint32_t crc = (uint32_t)header[8] | ((uint32_t)header[9] << 8) |
        ((uint32_t)header[10] << 16) | ((uint32_t)header[11] << 24);
    return badge_crc32(pixels, size) == crc;
}

bool display_power_ok(bool usb, uint16_t mv)
{
    return usb || (mv >= BADGE_EPD_MIN_MV && mv <= 4500);
}

bool scan_power_ok(bool usb, uint16_t mv)
{
    return usb || (mv >= BADGE_SCAN_MIN_MV && mv <= 4500);
}

uint32_t remaining_ms(uint32_t now, uint32_t deadline)
{
    return badge_due(now, deadline) ? 0 : deadline - now;
}

void refresh_result(refresh_t *r, uint32_t now, bool success)
{
    r->pending = !success;
    r->limited = true;
    r->next = now + BADGE_MIN_REFRESH_MS;
}

uint32_t refresh_wait(const refresh_t *r, uint32_t now)
{
    return r->limited ? remaining_ms(now, r->next) : 0;
}

bool can_vote_sleep(bool usb, bool pins_ready, bool rtc_ready, bool unchanged)
{
    return !usb && pins_ready && rtc_ready && unchanged;
}
