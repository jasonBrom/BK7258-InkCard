#pragma once
#include "terminal.h"
#include "elevation.h"

enum {
    NET_OFFLINE, NET_PAIRING, NET_CONFIRM, NET_LINKED,
    NET_JOINING, NET_ONLINE, NET_ERROR
};

void net_init(bool allow_wifi);
void net_watch_listener(void (*notify)(void));
void net_wifi_request(bool enabled);
bool net_wifi_serving(void);
void net_beacon(uint8_t mode,uint16_t mv,uint8_t power,const elevation_t *z);
bool net_lab_open(void);
bool net_lab_window(void);
bool net_lab_pending(void);
bool net_lab_io(uint8_t *data,unsigned len,bool write);
bool net_lab_authenticated(void);
void net_lab_finished(void);
bool net_lab_image_begin(uint8_t *chunk,unsigned bytes);
bool net_lab_image_wait(unsigned at);
bool net_lab_image_accept(unsigned at);
void net_lab_image_end(void);
void net_lab_drain(void);
bool net_mac(uint8_t mac[6]);
void net_forget(void);
int net_forget_state(void); /* 0 idle, 1 pending, 2 done, 3 persist failed */
void net_pair(void);
void net_confirm(unsigned code);
void net_cancel(void);
bool net_online(void);
uint32_t net_generation(void);
bool net_link_enter(uint32_t generation);
void net_link_leave(void);
bool net_app_linked(void);
bool net_pair_active(void);
int net_state(void);
unsigned net_code(void);
void net_live(uint16_t battery_mv,uint8_t supply);
void net_publish(const reading_t *sample, uint16_t battery_mv);
