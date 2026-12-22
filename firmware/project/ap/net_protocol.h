#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { NET_POINT = 65, NET_KEY = 32, NET_LIMIT = 125, NET_CHUNK = 17 };
typedef struct {
    uint8_t point[NET_POINT], key[NET_KEY];
    unsigned code;
} ink_session_t;

typedef struct {
    char ssid[33], pass[64];
} ink_wifi_t;

typedef struct {
    uint8_t instruction, size, used, bytes[NET_LIMIT];
} ink_packet_t;

void ink_wipe(void *p, size_t n);
bool ink_exchange(const uint8_t client[NET_POINT], ink_session_t *session);
bool ink_decrypt(const uint8_t key[NET_KEY], const ink_packet_t *packet, ink_wifi_t *out);
bool ink_wifi_valid(const ink_wifi_t *wifi);
bool ink_append(ink_packet_t *packet, const uint8_t *src, unsigned n);
