/* Push-to-talk, half duplex. Separate Xiaozhi, offline words and PC dictation.
 * The audio DMA ring is always in internal SRAM. Captured PCM lives in PSRAM.
 * The worker owns codec, DMA and socket lifetimes, including cancellation. */
#include "voice.h"
#include "board_io.h"
#include <os/os.h>
#include <os/mem.h>
#include <driver/aud_adc.h>
#include <driver/aud_common.h>
#include "speech_filter.h"
#include "local_words.h"
#include <driver/aud_dac.h>
#include <driver/audio_ring_buff.h>
#include <driver/trng.h>
#include <modules/pm.h>
#include <lwip/sockets.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
#include <errno.h>
#include <string.h>

extern bool net_online(void);

enum {
    SAMPLE_RATE = 16000,
    FRAME = 640,                 /* 20 ms, mono signed 16-bit little endian */
    PCM_BYTES = 3 * FRAME,       /* one Xiaozhi 60 ms frame */
    CAPTURE_LIMIT = 333 * PCM_BYTES,
    FIFO_BYTES = 9 * FRAME + 8,  /* SDK DMA requires an 8-byte pause guard */
    RECORD_BYTES = 4 + PCM_BYTES,
    TAG_BYTES = 16
};

typedef struct {
    struct sockaddr_in address;
    uint8_t key[32];
} bridge_t;

typedef struct {
    RingBufferContext ring;
    uint8_t fifo[FIFO_BYTES] __attribute__((aligned(4)));
    dma_id_t dma;
    bool initialized, started, capture;
} codec_t;

typedef struct {
    int fd;
    mbedtls_gcm_context cipher;
    uint32_t tx, rx;
    uint8_t plain[RECORD_BYTES] __attribute__((aligned(4)));
    uint8_t wire[RECORD_BYTES + TAG_BYTES] __attribute__((aligned(4)));
} channel_t;

static bridge_t bridge;
static char answer[512];
static int state;
typedef enum { XIAOZHI, LOCAL_WORDS, LAN_TEXT } route_t;
/* Changed only while idle; immutable from enqueue until the worker publishes. */
static route_t route;
static bool busy, finish, cancel;
static beken_semaphore_t command;
static beken_thread_t worker;
/* The semaphore is also used for a wake-policy change. Only a command
 * posted by an explicit action is allowed to start a conversation. */
static bool turn_requested;
static void signal_turn(void)
{
    __atomic_store_n(&turn_requested,true,__ATOMIC_RELEASE);
    rtos_set_semaphore(&command);
}

int voice_state(void)
{
    return __atomic_load_n(&state, __ATOMIC_ACQUIRE);
}

static void publish(int new_state)
{
    __atomic_store_n(&state, new_state, __ATOMIC_RELEASE);
}

static bool cancelled(void)
{
    return __atomic_load_n(&cancel, __ATOMIC_ACQUIRE);
}

static size_t utf8_prefix(const char *s, size_t limit)
{
    size_t n = strnlen(s, limit);
    while (n && ((unsigned char)s[n] & 0xc0) == 0x80) --n;
    return n;
}

void voice_answer(char *dst, size_t size)
{
    if (!dst || !size) return;
    uint32_t flags = rtos_enter_critical();
    size_t n = utf8_prefix(answer, size - 1);
    memcpy(dst, answer, n);
    dst[n] = 0;
    rtos_exit_critical(flags);
}

static void set_answer(const char *s)
{
    size_t n = utf8_prefix(s, sizeof(answer) - 1);
    uint32_t flags = rtos_enter_critical();
    memcpy(answer, s, n);
    answer[n] = 0;
    rtos_exit_critical(flags);
}

static int digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool voice_configure(const char *ipv4, uint16_t port, const char *key_hex)
{
    bridge_t cfg = {0};
    if (!ipv4 || !port || !key_hex || strlen(key_hex) != 64 ||
        lwip_inet_pton(AF_INET, ipv4, &cfg.address.sin_addr) != 1 ||
        cfg.address.sin_addr.s_addr == 0) return false;
    cfg.address.sin_family = AF_INET;
    cfg.address.sin_port = htons(port);
    for (size_t i = 0; i < sizeof(cfg.key); ++i) {
        int high = digit(key_hex[2*i]), low = digit(key_hex[2*i+1]);
        if (high < 0 || low < 0) {
            mbedtls_platform_zeroize(&cfg, sizeof(cfg));
            return false;
        }
        cfg.key[i] = (high << 4) | low;
    }
    uint32_t flags = rtos_enter_critical();
    bool accepted = !busy;
    if (accepted) bridge = cfg;
    rtos_exit_critical(flags);
    mbedtls_platform_zeroize(&cfg, sizeof(cfg));
    return accepted;
}

static void codec_close(codec_t *c)
{
    /* Mute before touching the analog output rails, including error paths. */
    board_output(PIN_AMP_EN, false);
    if (c->dma != DMA_ID_MAX) {
        if (c->started) bk_dma_stop(c->dma);
        if (c->initialized) bk_dma_deinit(c->dma);
        bk_dma_free(DMA_DEV_AUDIO, c->dma);
    }
    if (c->capture) {
        bk_aud_adc_stop();
        bk_aud_adc_deinit();
    } else {
        bk_aud_dac_stop();
        bk_aud_dac_deinit();
    }
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_DEFAULT);
}

/* BK7258 onboard_mic_stream reads 32-bit ADCL|ADCR even for mono.
 * Retain the 16-bit reader only as a control for spectrum diagnostics. */
enum { INPUT_PAIR, INPUT_SINGLE, INPUT_OLD, INPUT_HIGH, INPUT_RIGHT, INPUT_COUNT };
static bool codec_profile(codec_t *c, bool capture,unsigned rate,unsigned mode)
{
    memset(c, 0, sizeof(*c));
    c->capture = capture;
    c->dma = DMA_ID_MAX;
    board_output(PIN_AMP_EN, false);
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO, PM_CPU_FRQ_480M);
    uint32_t port = 0;
    if (capture) {
        aud_adc_config_t cfg = DEFAULT_AUD_ADC_CONFIG();
        cfg.samp_rate = SAMPLE_RATE;
        cfg.clk_src = AUD_CLK_XTAL;
        cfg.adc_chl = mode==INPUT_OLD?AUD_ADC_CHL_L:AUD_ADC_CHL_LR;
        cfg.adc_mode = mode==INPUT_SINGLE?AUD_ADC_MODE_SIGNAL_END:AUD_ADC_MODE_DIFFEN;
        if (bk_aud_adc_init(&cfg) != BK_OK || bk_aud_adc_get_fifo_addr(&port) != BK_OK) return false;
        if (bk_aud_adc_set_mic_mode(mode==INPUT_OLD?AUD_MIC_MIC1:AUD_MIC_BOTH, cfg.adc_mode) != BK_OK ||
            bk_aud_adc_set_gain(45) != BK_OK) return false;
        unsigned gain=mode==INPUT_HIGH?15:12;
        if (bk_aud_set_ana_mic0_gain(gain) != BK_OK) return false;
        if (mode!=INPUT_OLD && bk_aud_set_ana_mic1_gain(gain)!=BK_OK) return false;
    } else {
        aud_dac_config_t cfg = DEFAULT_AUD_DAC_CONFIG();
        cfg.samp_rate = rate;
        cfg.dac_chl = AUD_DAC_CHL_L;
        cfg.work_mode = AUD_DAC_WORK_MODE_DIFFEN;
        cfg.dac_gain = 0x22;
        if (bk_aud_dac_init(&cfg) != BK_OK || bk_aud_dac_get_fifo_addr(&port) != BK_OK) return false;
    }
    dma_id_t id = bk_dma_alloc(DMA_DEV_AUDIO);
    if ((unsigned)id >= DMA_ID_MAX) return false;
    c->dma = id;
    dma_config_t dma = {0};
    dma.mode = DMA_WORK_MODE_REPEAT;
    dma.chan_prio = 1;
    dma.src.dev = capture ? DMA_DEV_AUDIO_RX : DMA_DEV_DTCM;
    dma.dst.dev = capture ? DMA_DEV_DTCM : DMA_DEV_AUDIO;
    dma.src.width = capture && mode==INPUT_OLD ? DMA_DATA_WIDTH_16BITS : DMA_DATA_WIDTH_32BITS;
    dma.dst.width = capture ? DMA_DATA_WIDTH_32BITS : DMA_DATA_WIDTH_16BITS;
    dma.src.addr_inc_en = dma.dst.addr_inc_en = DMA_ADDR_INC_ENABLE;
    dma.src.addr_loop_en = dma.dst.addr_loop_en = DMA_ADDR_LOOP_ENABLE;
    dma.src.start_addr = capture ? port : (uint32_t)c->fifo;
    dma.dst.start_addr = capture ? (uint32_t)c->fifo : port;
    dma.src.end_addr = dma.src.start_addr + (capture ? 4 : FIFO_BYTES);
    dma.dst.end_addr = dma.dst.start_addr + (capture ? FIFO_BYTES : 4);
    if (bk_dma_init(id, &dma) != BK_OK) return false;
    c->initialized = true;
    if (bk_dma_set_transfer_len(id, (capture && mode!=INPUT_OLD)?2*FRAME:FRAME) != BK_OK) return false;
#if CONFIG_SPE
    bk_dma_set_dest_sec_attr(id, DMA_ATTR_SEC);
    bk_dma_set_src_sec_attr(id, DMA_ATTR_SEC);
#endif
    ring_buffer_init(&c->ring, c->fifo, FIFO_BYTES, id, capture ? RB_DMA_TYPE_WRITE : RB_DMA_TYPE_READ);
    if (!capture) {
        static uint8_t silence[FRAME];
        if (ring_buffer_write(&c->ring, silence, FRAME) != FRAME) return false;
    }
    if (bk_dma_start(id) != BK_OK) return false;
    c->started = true;
    if (capture) return bk_aud_adc_start() == BK_OK;
    if (bk_aud_dac_start() != BK_OK) return false;
    rtos_delay_milliseconds(10);
    if (cancelled()) return false;
    board_output(PIN_AMP_EN, true);
    return true;
}

static bool codec_open_rate(codec_t *c,bool capture,unsigned rate)
{ return codec_profile(c,capture,rate,INPUT_PAIR); }

static bool adc_pair_read(codec_t *c,uint8_t *dest)
{
    int16_t both[FRAME] __attribute__((aligned(4)));
    bool ok=ring_buffer_read(&c->ring,(uint8_t*)both,sizeof(both))==sizeof(both);
    if(ok){
        for(unsigned j=0;j<FRAME/2;j++)memcpy(dest+2*j,&both[2*j],2);
    }
    mbedtls_platform_zeroize(both,sizeof(both));
    return ok;
}

static bool codec_open(codec_t *c,bool capture)
{ return codec_open_rate(c,capture,SAMPLE_RATE); }

static unsigned capture_pcm(codec_t *c, uint8_t *pcm)
{
    if (!codec_open(c, true)) return 0;
    uint32_t progress = rtos_get_time();
    unsigned used = 0, settle = MIC_WARMUP_FRAMES;
    const unsigned limit = route == LOCAL_WORDS ? PCM_BYTES * 83 : CAPTURE_LIMIT;
    while (!cancelled() && !__atomic_load_n(&finish, __ATOMIC_ACQUIRE) && used < limit) {
        if (ring_buffer_get_fill_size(&c->ring) < 2*FRAME) {
            if (rtos_get_time() - progress > 500) return 0;
            rtos_delay_milliseconds(5);
            continue;
        }
        if (!adc_pair_read(c,pcm+used)) return 0;
        if (settle) {
            if (--settle == 0) publish(VOICE_LISTENING);
        } else used += FRAME;
        progress = rtos_get_time();
    }
    if (used < 3 * FRAME || cancelled()) return 0;
    unsigned aligned = (used + PCM_BYTES - 1) / PCM_BYTES * PCM_BYTES;
    memset(pcm + used, 0, aligned - used);
    return aligned;
}

static bool play_pcm(codec_t *c, uint8_t *src)
{
    uint32_t start = rtos_get_time();
    while (ring_buffer_get_free_size(&c->ring) < PCM_BYTES + 8) {
        if (cancelled() || rtos_get_time() - start > 500) return false;
        rtos_delay_milliseconds(5);
    }
    return !cancelled() && ring_buffer_write(&c->ring, src, PCM_BYTES) == PCM_BYTES;
}

static bool wait_socket(int fd, bool write, uint32_t since, uint32_t timeout)
{
    while (!cancelled() && net_online() && rtos_get_time() - since < timeout) {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(fd, &ready);
        struct timeval interval = {0, 100000};
        int result = lwip_select(fd + 1, write ? NULL : &ready, write ? &ready : NULL, NULL, &interval);
        if (result > 0) return true;
        if (result < 0 && errno != EINTR) return false;
    }
    return false;
}

static bool exchange(int fd, bool write, uint8_t *buf, size_t len, uint32_t timeout)
{
    uint32_t start = rtos_get_time();
    while (len) {
        if (!wait_socket(fd, write, start, timeout)) return false;
        int n = write ? lwip_send(fd, buf, len, 0) : lwip_recv(fd, buf, len, 0);
        if (n < 0 && (errno == EWOULDBLOCK || errno == EAGAIN || errno == EINTR)) continue;
        if (n <= 0) return false;
        buf += n;
        len -= n;
    }
    return true;
}

/* Fixed length, authenticated records. A fresh HMAC-derived session key binds
 * the client's and server's challenges. Independent nonce namespaces prevent
 * a message from being reflected back to its sender or replayed out of order. */
static bool record(channel_t *ch, bool write, uint32_t timeout)
{
    uint8_t nonce[12] = {0};
    nonce[0] = write ? 'C' : 'S';
    uint32_t seq = htonl(write ? ch->tx++ : ch->rx++);
    memcpy(nonce + 8, &seq, 4);
    uint8_t *tag = ch->wire + RECORD_BYTES;
    if (write) {
        if (mbedtls_gcm_crypt_and_tag(&ch->cipher, MBEDTLS_GCM_ENCRYPT, RECORD_BYTES,
                nonce, sizeof(nonce), NULL, 0, ch->plain, ch->wire, TAG_BYTES, tag)) return false;
        return exchange(ch->fd, true, ch->wire, sizeof(ch->wire), timeout);
    }
    return exchange(ch->fd, false, ch->wire, sizeof(ch->wire), timeout) &&
        mbedtls_gcm_auth_decrypt(&ch->cipher, RECORD_BYTES, nonce, sizeof(nonce),
            NULL, 0, tag, TAG_BYTES, ch->wire, ch->plain) == 0;
}

static bool connect_bridge(channel_t *ch)
{
    int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    ch->fd = fd;
    if (fd < 0) return false;
    unsigned long nonblocking = 1;
    if (lwip_ioctl(fd, FIONBIO, &nonblocking)) return false;
    if (lwip_connect(fd, (const struct sockaddr *)&bridge.address, sizeof(bridge.address))) {
        if (errno != EINPROGRESS || !wait_socket(fd, true, rtos_get_time(), 5000)) return false;
        int err = 0;
        socklen_t n = sizeof(err);
        if (lwip_getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n) || err) return false;
    }
    uint8_t challenge[36] = {'I','K','V','1'};
    if (route == LAN_TEXT) challenge[2]='L';
    if (bk_fill_rand(challenge + 4, 16) != BK_OK ||
        !exchange(fd, true, challenge, 20, 5000) || !exchange(fd, false, challenge + 20, 16, 5000)) return false;
    const mbedtls_md_info_t *sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    uint8_t key[32];
    bool ok = sha && !mbedtls_md_hmac(sha, bridge.key, 32, challenge, sizeof(challenge), key) &&
              !mbedtls_gcm_setkey(&ch->cipher, MBEDTLS_CIPHER_ID_AES, key, 256);
    mbedtls_platform_zeroize(key, sizeof(key));
    return ok && record(ch, false, 5000) && !memcmp(ch->plain, route == LAN_TEXT ? "RDYL" : "RDY1", 4);
}

static bool ask(channel_t *ch, uint8_t *pcm, unsigned len)
{
    if (!connect_bridge(ch)) return false;
    memcpy(ch->plain, "PCM1", 4);
    for (unsigned i = 0; i < len; i += PCM_BYTES) {
        memcpy(ch->plain + 4, pcm + i, PCM_BYTES);
        if (!record(ch, true, 5000)) return false;
    }
    memset(ch->plain, 0, RECORD_BYTES);
    memcpy(ch->plain, "DONE", 4);
    return record(ch, true, 5000);
}

static bool reply(channel_t *ch, codec_t *codec)
{
    bool opened = false, ok = false;
    uint32_t start = rtos_get_time();
    unsigned frames = 0;
    while (!cancelled() && rtos_get_time() - start < 150000 &&
           record(ch, false, frames ? 20000 : 60000)) {
        if (!memcmp(ch->plain, "TEXT", 4)) {
            ch->plain[RECORD_BYTES-1] = 0;
            set_answer((const char *)ch->plain + 4);
        } else if (!memcmp(ch->plain, "PCM1", 4)) {
            if (++frames > 1500) break;
            if (!opened) {
                opened = true;
                if (!codec_open(codec, false)) break;
                publish(VOICE_PLAYING);
            }
            if (!play_pcm(codec, ch->plain + 4)) break;
        } else if (!memcmp(ch->plain, "DONE", 4)) {
            if (!frames) break;
            uint32_t drain = rtos_get_time();
            while (!cancelled() && ring_buffer_get_fill_size(&codec->ring) &&
                   rtos_get_time() - drain < 500) rtos_delay_milliseconds(5);
            ok = !cancelled() && !ring_buffer_get_fill_size(&codec->ring);
            if (ok) rtos_delay_milliseconds(10);
            break;
        } else break;
    }
    if (opened) codec_close(codec);
    return ok;
}

static int failure(void)
{
    return route != LOCAL_WORDS && !net_online() ? VOICE_OFFLINE : VOICE_ERROR;
}

/* Only a single text record followed by DONE is valid here. Never open DAC. */
static int receive_text(channel_t *ch)
{
    if (!record(ch,false,60000)) return failure();
    bool miss=!memcmp(ch->plain,"NONE",4);
    if (!miss && memcmp(ch->plain,"TEXT",4)) return VOICE_ERROR;
    char result[sizeof(answer)]={0};
    if (!miss) {
        const char *p=(const char *)ch->plain+4;
        size_t n=strnlen(p,sizeof(result));
        if (!n || n>=sizeof(result)) return VOICE_ERROR;
        memcpy(result,p,n);
    }
    bool done=record(ch,false,5000) && !memcmp(ch->plain,"DONE",4);
    if (done && !miss && !cancelled()) set_answer(result);
    mbedtls_platform_zeroize(result,sizeof(result));
    if (!done) return failure();
    return miss ? VOICE_MISS : VOICE_DONE;
}

#include "assistant_store.inc"
#include "wake.inc"
#include "xz_net.inc"
#include "xz_session.inc"
#include "xz_client.inc"
static int turn(void)
{
    if(route==XIAOZHI && (xprobe||!bridge.address.sin_port))return xturn();
    codec_t *codec = os_zalloc(sizeof(*codec));
    channel_t *ch = NULL;
    uint8_t *pcm = psram_malloc(CAPTURE_LIMIT);
    int outcome = VOICE_ERROR;
    if (codec && pcm && !cancelled()) {
        unsigned len = capture_pcm(codec, pcm);
        codec_close(codec);
        if (route!=XIAOZHI) {
            /* Local turns have no audio reply. Release the 5.8 kB DMA FIFO now. */
            mbedtls_platform_zeroize(codec,sizeof(*codec));
            os_free(codec);
            codec=NULL;
        }
        if (len && !cancelled()) {
            publish(VOICE_THINKING);
            signal_stats_t stats;
            bool signal=speech_filter((int16_t*)pcm,len/2,&stats);
            /* Preserve the existing explicit send behavior for Xiaozhi. */
            if (!signal && route!=XIAOZHI) {
                outcome=VOICE_QUIET;
            } else if (route==LOCAL_WORDS) {
                char result[128]={0};
                int rc=local_words((int16_t*)pcm,len/2,result,sizeof(result),cancelled);
                if (rc==1 && !cancelled()) set_answer(result);
                mbedtls_platform_zeroize(result,sizeof(result));
                outcome=rc<0 ? VOICE_ERROR : rc ? VOICE_DONE : VOICE_MISS;
            } else if (!cancelled() && (ch=os_zalloc(sizeof(*ch)))) {
                mbedtls_gcm_init(&ch->cipher);
                ch->fd=-1;
                if (ask(ch,pcm,len)) {
                    if (route==LAN_TEXT) outcome=receive_text(ch);
                    else outcome=reply(ch,codec) ? VOICE_DONE : failure();
                } else outcome=failure();
                if (ch->fd>=0) lwip_close(ch->fd);
                mbedtls_gcm_free(&ch->cipher);
            }
        }
    }
    if (pcm) {
        mbedtls_platform_zeroize(pcm, CAPTURE_LIMIT);
        psram_free(pcm);
    }
    if (ch) {
        mbedtls_platform_zeroize(ch, sizeof(*ch));
        os_free(ch);
    }
    if (codec) {
        mbedtls_platform_zeroize(codec, sizeof(*codec));
        os_free(codec);
    }
    return outcome;
}

static void run(void *unused)
{
    (void)unused;
    for (;;) {
        woke=false;
        unsigned f=rtos_enter_critical();
        bool listen=wake_allowed;
        rtos_exit_critical(f);
        if(rtos_get_semaphore(&command,listen?120u:BEKEN_WAIT_FOREVER)==BK_OK){
            if(!__atomic_exchange_n(&turn_requested,false,__ATOMIC_ACQ_REL))continue;
        }else{
            woke=wait_wake();
            if(!woke)continue;
        }
        int outcome = turn();
        if(warm_mic){drop_mic(warm_mic);warm_mic=NULL;}
        xprobe=false;
        uint32_t flags = rtos_enter_critical();
        if (cancelled()) {
            mbedtls_platform_zeroize(answer,sizeof(answer));
            rtos_exit_critical(flags);
            /* Leave busy set until all live transcript bytes are gone. */
            if(heard || story)xclear_story();
            flags=rtos_enter_critical();
        }
        publish(cancelled() ? VOICE_IDLE : outcome);
        busy = false;
        rtos_exit_critical(flags);
    }
}

void voice_init(void)
{
    if (worker) return;
    board_output(PIN_AMP_EN, false);
    assistant_boot();
    if (bk_trng_driver_init() != BK_OK || bk_dma_driver_init() != BK_OK ||
        rtos_init_semaphore(&command, 1) != BK_OK) {
        publish(VOICE_ERROR);
        return;
    }
    if (rtos_create_psram_thread(&worker, 5, "voice", run, 131072, NULL) != BK_OK) {
        rtos_deinit_semaphore(&command);
        worker = NULL;
        publish(VOICE_ERROR);
    }
}

void voice_stop(void)
{
    voice_offer_environment(NULL);
    uint32_t flags = rtos_enter_critical();
    wake_allowed=false;
    __atomic_store_n(&cancel, true, __ATOMIC_RELEASE);
    bool clear=!busy;
    if (clear) {
        mbedtls_platform_zeroize(answer,sizeof(answer));
        publish(VOICE_IDLE);
    }
    rtos_exit_critical(flags);
    /* The UI is the only caller. Wake is disabled and the command owner
     * is idle, so scrub the two PSRAM buffers outside the critical section. */
    if(clear && (heard || story))xclear_story();
}

static bool local_address(uint32_t ip)
{
    /* VOICE.CFG may have been created for the separate Xiaozhi bridge. */
    return (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8;
}

static void start_or_finish(route_t mode)
{
    bool online = mode == LOCAL_WORDS || net_online();
    bool start = false;
    uint32_t flags = rtos_enter_critical();
    if (busy) {
        if (voice_state() == VOICE_LISTENING || voice_state()==VOICE_FOLLOW) __atomic_store_n(&finish, true, __ATOMIC_RELEASE);
        else __atomic_store_n(&cancel, true, __ATOMIC_RELEASE);
    } else if (!online) publish(VOICE_OFFLINE);
    else if (!worker || (mode == LAN_TEXT && !bridge.address.sin_port) ||
             (mode == LAN_TEXT && !local_address(ntohl(bridge.address.sin_addr.s_addr)))) publish(VOICE_ERROR);
    else {
        route = mode;
        mbedtls_platform_zeroize(answer,sizeof(answer));
        busy = true;
        __atomic_store_n(&finish, false, __ATOMIC_RELEASE);
        __atomic_store_n(&cancel, false, __ATOMIC_RELEASE);
        publish(VOICE_STARTING);
        start = true;
    }
    rtos_exit_critical(flags);
    if (start) signal_turn();
}

void voice_toggle(void)
{
    start_or_finish(XIAOZHI);
}

void voice_local(bool computer)
{
    start_or_finish(computer ? LAN_TEXT : LOCAL_WORDS);
}

/* Explicit local self-test. Share the codec exclusion with the voice worker,
 * never open the network or the TF card. Called on the UI task only. */
#include "mic_meter.h"
static codec_t meter_codec;
void mic_poll(mic_meter_t *m,bool request,bool visible)
{
    if(!mic_active(m)){
        if(!request || !visible)return;
        *m=(mic_meter_t){.phase=MIC_ERROR};
        uint32_t flags=rtos_enter_critical();
        bool acquired=worker && !busy && !wake_owns;
        if(acquired)busy=true;
        rtos_exit_critical(flags);
        if(!acquired)return;
        if(!codec_open(&meter_codec,true))goto finish;
        m->start=rtos_get_time();
        m->phase=MIC_BASE;
        return;
    }
    if(!visible || request){m->phase=MIC_CANCEL;goto finish;}
    uint32_t elapsed=rtos_get_time()-m->start;
    int16_t frame[FRAME/2] __attribute__((aligned(4)));
    for(unsigned i=0;i<4 && ring_buffer_get_fill_size(&meter_codec.ring)>=2*FRAME;i++){
        if(!adc_pair_read(&meter_codec,(uint8_t*)frame)){
            m->phase=MIC_ERROR;
            mbedtls_platform_zeroize(frame,sizeof frame);
            goto finish;
        }
        if(elapsed>=MIC_WARMUP_MS)mic_frame(m,frame,FRAME/2);
        mbedtls_platform_zeroize(frame,sizeof frame);
    }
    if(m->phase==MIC_BASE && elapsed>=MIC_WARMUP_MS+2000)m->phase=mic_phase_end(m);
    if(m->phase==MIC_SPEAK && elapsed>=MIC_WARMUP_MS+8000)m->phase=mic_phase_end(m);
    if(mic_active(m))return;
finish:
    codec_close(&meter_codec);
    mbedtls_platform_zeroize(&meter_codec,sizeof meter_codec);
    uint32_t endflags=rtos_enter_critical();
    busy=false;
    rtos_exit_critical(endflags);
}

static bool focus_requested;
bool voice_focus_requested(void)
{
    return __atomic_exchange_n(&focus_requested,false,__ATOMIC_ACQ_REL);
}
#include "music.inc"
