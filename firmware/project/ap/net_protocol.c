#include "net_protocol.h"
#include <string.h>
#include <driver/trng.h>
#include <mbedtls/ecdh.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>

void ink_wipe(void *p, size_t n)
{
    volatile uint8_t *v = p;
    while (n--) *v++ = 0;
}

/* Each ATT write is [instruction, byte offset, total bytes, up to 17 bytes].
 * Reject holes and overlaps, and let a new first fragment restart a transfer. */
bool ink_append(ink_packet_t *packet, const uint8_t *src, unsigned n)
{
    if (!src || n < 4 || n > 3 + NET_CHUNK) return false;
    unsigned kind = src[0], offset = src[1], size = src[2], count = n - 3;
    if (!(kind == 1 ? size == NET_POINT : kind == 2 && size >= 39 && size <= NET_LIMIT))
        return false;
    if (offset + count > size) return false;
    if (offset == 0) {
        packet->instruction = kind;
        packet->size = size;
        packet->used = 0;
    }
    if (kind != packet->instruction || offset != packet->used || size != packet->size)
        return false;
    memcpy(packet->bytes + offset, src + 3, count);
    packet->used += count;
    return true;
}

static int random_bytes(void *ctx, unsigned char *dst, size_t n)
{
    (void)ctx;
    return bk_fill_rand(dst, n);
}

bool ink_exchange(const uint8_t client[NET_POINT], ink_session_t *session)
{
    mbedtls_ecp_group group;
    mbedtls_ecp_point peer, self;
    mbedtls_mpi secret, shared;
    uint8_t material[1 + NET_KEY + 2 * NET_POINT] = {0};
    uint8_t check[32] = {0};
    size_t size = 0;
    bool ok = false;
    mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point_init(&peer);
    mbedtls_ecp_point_init(&self);
    mbedtls_mpi_init(&secret);
    mbedtls_mpi_init(&shared);
    if (client[0] != 4 || bk_trng_driver_init() ||
        mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP256R1) ||
        mbedtls_ecp_point_read_binary(&group, &peer, client, NET_POINT) ||
        mbedtls_ecp_check_pubkey(&group, &peer) ||
        mbedtls_ecdh_gen_public(&group, &secret, &self, random_bytes, NULL) ||
        mbedtls_ecp_point_write_binary(&group, &self, MBEDTLS_ECP_PF_UNCOMPRESSED,
                                       &size, session->point, NET_POINT) ||
        size != NET_POINT ||
        mbedtls_ecdh_compute_shared(&group, &shared, &peer, &secret, random_bytes, NULL) ||
        mbedtls_mpi_write_binary(&shared, &material[1], NET_KEY)) goto done;
    /* Bind both public keys to the code and key, using separate domains. */
    memcpy(material + 1 + NET_KEY, client, NET_POINT);
    memcpy(material + 1 + NET_KEY + NET_POINT, session->point, NET_POINT);
    material[0] = 1;
    if (mbedtls_sha256(material, sizeof(material), check, 0)) goto done;
    material[0] = 2;
    if (mbedtls_sha256(material, sizeof(material), session->key, 0)) goto done;
    session->code = (((uint32_t)check[0] << 24) | ((uint32_t)check[1] << 16) |
                     ((uint32_t)check[2] << 8) | check[3]) % 1000000u;
    ok = true;
done:
    mbedtls_mpi_free(&shared);
    mbedtls_mpi_free(&secret);
    mbedtls_ecp_point_free(&self);
    mbedtls_ecp_point_free(&peer);
    mbedtls_ecp_group_free(&group);
    ink_wipe(material, sizeof(material));
    ink_wipe(check, sizeof(check));
    if (!ok) ink_wipe(session, sizeof(*session));
    return ok;
}

bool ink_wifi_valid(const ink_wifi_t *wifi)
{
    return wifi->ssid[0] && memchr(wifi->ssid, 0, sizeof(wifi->ssid)) &&
           memchr(wifi->pass, 0, sizeof(wifi->pass)) && strlen(wifi->pass) >= 8;
}

bool ink_decrypt(const uint8_t key[NET_KEY], const ink_packet_t *packet, ink_wifi_t *out)
{
    uint8_t clear[NET_LIMIT - 28] = {0};
    mbedtls_gcm_context gcm;
    bool ok = false;
    memset(out, 0, sizeof(*out));
    if (packet->used != packet->size || packet->size < 39 || packet->size > NET_LIMIT)
        return false;
    size_t n = packet->size - 28;
    mbedtls_gcm_init(&gcm);
    if (mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) ||
        mbedtls_gcm_auth_decrypt(&gcm, n, packet->bytes, 12, NULL, 0,
                                 packet->bytes + 12 + n, 16, packet->bytes + 12, clear))
        goto done;
    unsigned a = clear[0], b = clear[1];
    if (a == 0 || a > 32 || b < 8 || b > 63 || a + b + 2 != n || memchr(clear + 2, 0, n - 2))
        goto done;
    memcpy(out->ssid, clear + 2, a);
    memcpy(out->pass, clear + 2 + a, b);
    ok = true;
done:
    mbedtls_gcm_free(&gcm);
    ink_wipe(clear, sizeof(clear));
    return ok;
}
