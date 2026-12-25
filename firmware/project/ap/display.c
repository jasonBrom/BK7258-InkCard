#include "board_io.h"
static uint64_t visible_ms;
static uint32_t visible_frames;
uint64_t epd_drive_ms(uint32_t *activations)
{
    *activations=visible_frames;
    return visible_ms;
}
#if BADGE_EPD_ENABLE
#include <os/os.h>
#include <driver/gpio.h>
#include <driver/spi.h>
#include "gpio_driver.h"
#include <string.h>
#include <os/mem.h>
#include "ink_change.h"
#include "ink_phase.h"
#include "ink_exposure.h"
#include "ink_dwell.h"
#ifndef BOOK_HOST_TEST
#include <driver/aon_rtc.h>
#endif

/* EPD0426A02. Only the UI task owns SPI and panel power. Analog rails
 * are disabled after standard pages. Only bounded trials hold them. */
static beken_semaphore_t sent;
/* The largest idle slice is 4 native bytes x 480 rows. Retain
 * that much, but keep the original 1,600-byte submission limit. */
enum { TX_LIMIT=1600u, STRIPE_WIDTH=4u, PAIR_SIZE=STRIPE_WIDTH*BADGE_W, LUT_BYTES=105u };
static uint8_t tx[PAIR_SIZE];
static uint8_t ctl_tx[LUT_BYTES];
static uint8_t *shown;
static uint32_t shown_crc, idle_at, cache_until, factory_lut_at;
static bool synced, powered, bus, hot, custom, primed, blocked, online_lut;
static bool needs_clean, fast_play, unchecked, conditioned_wave;
static unsigned loaded_gear, completions;
static unsigned text_wave;
/* Rev 1.0 table 12-1 specifies 40 ns SI hold after a rising edge.
 * BK7258 AP uses XTAL / (2 * floor(XTAL/(2*baud))). Requesting an
 * intermediate 10 or 12 MHz still selects 13 MHz on its 26 MHz XTAL.
 * Divisor 2 keeps a nominal 76.9 ns half-cycle on this board. */
enum { PANEL_SPI_HZ=6500000u, RELEASE_MS=2u, SPI_WAIT_MS=100u };
static uint32_t short_lows,busy_rejects;
static ink_phase_t *phase;
static unsigned phase_n;
static ink_work_t phase_work;
static bool phase_unavailable,continued_only;
bool epd_motion_pending(void){return hot && phase_n && phase_work.more;}
bool epd_last_continuation(void){return continued_only;}
static uint32_t erased_total,retire_at;
static bool picture_outstanding;
/* Stock waveform only. Count actual bit transitions, never SPI bytes or
 * redraw requests. The passive sensor UI polls this state on ordinary samples.
 * Nothing in this policy sleeps the UI thread or starts a refresh by timer. */
static uint32_t stock_finished,stock_flips,stock_full_at;
static unsigned stock_gap;
static bool stock_large;
static ink_exposure_t exposure;
static ink_dwell_t dwell;
static ink_home_t home;
/* Only the UI-task poll wrapper grants a writable, freshly drawn home
 * canvas. Read-only callers of epd_present never acquire this capability. */
static uint8_t *home_canvas;
/* Retain glass content across controller sleep. Only a completed drive
 * commits a role. Count actual stock activations, not timer ticks. */
static unsigned glass_photo;
/* No differential history exists while the glass carries a two-plane image. */
static bool gray_glass,gray_fault,gray_deep,gray_more;
static uint32_t gray_high_crc,gray_low_crc;
static unsigned stock_passes;
enum { STOCK_PASS_LIMIT=96, STOCK_REST_MS=300000u };
uint32_t epd_air_wait(uint32_t now)
{
    if(!stock_gap)return 0;
    uint32_t elapsed=now-stock_finished;
    if(elapsed>=stock_gap){stock_gap=0;return 0;}
    return stock_gap-elapsed;
}
bool epd_air_care(uint32_t now)
{
    return (stock_large || stock_flips>=INK_DOTS || stock_passes>=STOCK_PASS_LIMIT ||
            exposure.peak>=EX_LIMIT) &&
        now-stock_full_at>=STOCK_REST_MS && !epd_air_wait(now);
}
/* Only at an already eligible, hands-off sensor update. If this exact
 * pair of bitmaps would saturate a tile or the flip budget, send the
 * new bitmap once as a factory clear. Do not first flash a difficult
 * differential, then wait for the next sensor change to remove it.
 * The pass count is still a hard backstop, not a predictive trigger. */
static unsigned crosses_budget(uint32_t now,ink_delta_t ink,const uint8_t *next)
{
    if(!ink.flips || now-stock_full_at<STOCK_REST_MS || epd_air_wait(now))return 0;
    if(ink.flips>=INK_DENSE || stock_flips+ink.flips>=INK_DOTS)return 1;
    /* A single pass can add at most 512 per tile. */
    if(exposure.peak>=EX_LIMIT-512 && ink_peak(&exposure,shown,next,NULL)>=EX_LIMIT)return 2;
    return 0;
}
uint32_t epd_clean_wait(uint32_t now)
{
    if(!needs_clean || (!picture_outstanding && erased_total<INK_RETIRE))return UINT32_MAX;
    return remaining_ms(now,retire_at);
}
static bool rapid_completed,awake_cache,full_completed;
/* A confirmed F7 leaves both planes identical. The optional first
 * differential can therefore use the existing RAM, even on a controller
 * that swaps planes. Never arm from incomplete transfers or fast LUTs. */
static bool base_pending,base_release,base_disabled,base_usb;
enum { BASE_REST_MS=12u, BASE_EXPIRE_MS=350u };
bool epd_last_full(void){return full_completed;}
bool epd_last_rapid(void){return rapid_completed;}
static epd_idle_fn wait_hook;
static uint32_t panel_us(void)
{
#ifdef BOOK_HOST_TEST
    return rtos_get_time()*1000u;
#else
    return (uint32_t)bk_aon_rtc_get_us();
#endif
}
typedef struct {unsigned x,y,w,h;} area_t;
typedef struct {uint16_t lo,hi;} band_t;
enum { BANDS=100, STAGE_FIRST=47, STAGE_END=69, FAR_BANDS=STAGE_END-STAGE_FIRST,
       DIRTY_BANDS=BANDS+FAR_BANDS };
static band_t previous[DIRTY_BANDS];
typedef struct {
    uint32_t at,due,slowest;
    unsigned first,bytes,stripes;
    bool armed,prose;
} repair_t;
/* Separate reader budget. A repeated page, menu or changing footer must
 * not spend it. Count successful, substantial transitions and choose at
 * most one factory drive for the destination. No timer-driven flash. */
enum { PROSE_MIN_FLIPS=INK_DOTS/40u, PROSE_BUDGET=INK_DOTS*2u,
       PROSE_TURNS=12, PROSE_REST_MS=60000u };
static unsigned prose_flips,prose_turns;
static repair_t repair;
enum { MAX_WINDOWS=18, IDLE_MS=2100, USB_CACHE_MS=6800, USB_READ_MS=45000, PLAY_IDLE_MS=180, BROWSE_IDLE_MS=800,
       AWAKE_READ_MS=30000, AWAKE_CHAT_MS=6800 };
static const area_t screen={0,0,800,480};
static bool stock_range(area_t a,bool full);

static void tx_done(spi_id_t id,void *ctx)
{
    (void)id;(void)ctx;
    rtos_set_semaphore(&sent);
}
static bool send(const uint8_t *data,unsigned n)
{
    /* BUSY is normally low for the entire transaction. Abort also on
     * an unexpected assertion between chunks. Never try to send sleep
     * into an active controller, or reuse its RAM after a failed write. */
    if(!n || n>TX_LIMIT)return false;
    if(board_level(PIN_EPD_BUSY)){busy_rejects++;return false;}
    return bk_spi_write_bytes_async(SPI_ID_1,data,n)==BK_OK &&
           rtos_get_semaphore(&sent,SPI_WAIT_MS)==BK_OK;
}
/* Configure the pins once per power-up. Do not disconnect and remap
 * pinmux between every command/data byte. */
static void set_pin(unsigned pin,bool value)
{
#ifdef BOOK_HOST_TEST
    board_output(pin,value);
#else
    bk_gpio_set_output_value(pin,value);
#endif
}
static bool command(uint8_t cmd,const uint8_t *data,unsigned size)
{
    if(size>sizeof ctl_tx || (size && !data))return false;
    set_pin(PIN_EPD_DC,false);
    set_pin(PIN_EPD_CS,false);
    /* Keep command storage separate. Address changes between
     * two matching writes must never alter their packed pixels. */
    ctl_tx[0]=cmd;
    bool ok=send(ctl_tx,1);
    if(size && ok){
        set_pin(PIN_EPD_DC,true);
        memcpy(ctl_tx,data,size);
        ok=send(ctl_tx,size);
    }
    set_pin(PIN_EPD_CS,true);
    return ok;
}
static bool reg(uint8_t cmd,uint8_t value){return command(cmd,&value,1);}
/* Require a second low sample before touching RAM or removing power.
 * Count the whole wait against a single deadline, even for a chattering
 * wire. Do not add a frame delay to the optional short-pulse sequence. */
static bool ready(bool driving,bool confirm)
{
    uint32_t start=rtos_get_time();
    for(;;){
        if(!board_level(PIN_EPD_BUSY)){
            if(!confirm)return true;
            rtos_delay_milliseconds(RELEASE_MS);
            if(!board_level(PIN_EPD_BUSY))return true;
            short_lows++;
        }
        uint32_t now=rtos_get_time();
        if((uint32_t)(now-start)>=15000u)return false;
        if(wait_hook)wait_hook(now,driving && !gray_more);
        rtos_delay_milliseconds(hot?1u:3u);
    }
}
/* An unacknowledged 20h can still have reached the panel. SSD1677
 * pp.27,41: do not interrupt a master activation. On this fault path
 * only, allow one SPI timeout for a late edge, then wait for a stable
 * release with the existing stuck-line deadline. No command retry,
 * no additional SPI, and never infer a successful image from BUSY. */
static bool uncertain_start(uint8_t mode,bool driving,bool tx_failed)
{
    uint32_t start=rtos_get_time();
    bool seen;
    while(!(seen=board_level(PIN_EPD_BUSY)) &&
          (uint32_t)(rtos_get_time()-start)<SPI_WAIT_MS)
        rtos_delay_milliseconds(1);
    bool released=ready(driving,true);
    if(!released)blocked=true;
    BK_LOGI("ink","EPUNC=%u,%u,%u,%u,%u\r\n",(unsigned)mode,(unsigned)tx_failed,
        (unsigned)seen,(unsigned)released,(unsigned)(rtos_get_time()-start));
    (void)mode;(void)tx_failed;
    return false;
}
static bool activate(uint8_t mode,bool require_busy)
{
    if(!reg(0x22,mode))return false;
    uint32_t started=require_busy?rtos_get_time():0;
    if(!command(0x20,NULL,0))return uncertain_start(mode,require_busy,true);
    rtos_delay_milliseconds(2);
    if(require_busy){
        /* Don't interpret a late rising edge as an instantaneous update.
         * Missing BUSY is still a failed drive. Never advance history
         * from a timeout or use the delays as substitutes for BUSY. */
        uint32_t after=rtos_get_time();
        unsigned grace=(mode==0xCC || mode==0x0C)?3u:18u;
        while(!board_level(PIN_EPD_BUSY)){
            if((uint32_t)(rtos_get_time()-after)>=grace)
                return uncertain_start(mode,true,false);
            rtos_delay_milliseconds(1);
        }
    }
    bool ok=ready(require_busy,mode!=0xCC && mode!=0x0C);
    if(ok && require_busy){
        visible_frames++;
        visible_ms+=(uint32_t)(rtos_get_time()-started);
    }
    return ok;
}
static void shutdown_panel(bool normal)
{
    base_pending=repair.armed=false;
    if(!powered)return;
    bool ok=normal && bus;
    if(ok && hot)ok=activate(0x03,false);
    /* SSD1677 Rev 1.0, R10h bits 1:0 = 11. BUSY stays high after
     * deep sleep, so do not wait on it until the next hardware reset. */
    if(ok)ok=reg(0x10,3);
    if(ok)rtos_delay_milliseconds(100);
    if(phase_n){
        /* Lost analog continuity or a deliberate end of an experiment.
         * Never pick up a partial exposure after a power interruption. */
        phase_n=0;phase_work=(ink_work_t){0};synced=false;
    }
    if(!ok)synced=false;
    if(bus){
        bk_spi_unregister_tx_finish_isr(SPI_ID_1);
        bk_spi_deinit(SPI_ID_1);
    }
    board_output(PIN_EPD_CS,false);
    board_output(PIN_EPD_DC,false);
    board_output(PIN_EPD_RST,false);
    board_input(PIN_EPD_SCK);
    board_input(PIN_EPD_MOSI);
    board_output(PIN_EPD_EN,false);
    BK_LOGI("ink","EPOFF=%u,%u\r\n",(unsigned)rtos_get_time(),(unsigned)ok);
    powered=bus=hot=custom=primed=online_lut=awake_cache=false;
    memset(previous,0,sizeof previous);
}

uint32_t epd_base_wait(uint32_t now)
{
    if(!base_pending)return UINT32_MAX;
    return remaining_ms(now,stock_finished+BASE_REST_MS);
}

/* No rewrite, fake sensor delta, inversion or user waveform. Keep a
 * short input window after BUSY releases and reject a stale request.
 * A failed optional pass never starts a loop of forced full refreshes. */
bool epd_base_poll(uint32_t now,bool allow,epd_idle_fn poll)
{
    if(!base_pending)return false;
    uint32_t age=now-stock_finished;
    if(!allow || age>BASE_EXPIRE_MS || !powered || !bus || !synced ||
       !primed || !full_completed || hot || custom || blocked || !shown){
        base_pending=false;
        if(base_release)shutdown_panel(true);
        BK_LOGI("ink","EPDROP=%u,%u,%u\r\n",(unsigned)now,(unsigned)age,(unsigned)allow);
        return false;
    }
    if(age<BASE_REST_MS)return false;
    base_pending=false;
    wait_hook=poll;
    uint32_t started=rtos_get_time();
    bool ok=!board_level(PIN_EPD_BUSY) && badge_crc32(shown,BADGE_FB_SIZE)==shown_crc &&
        stock_range(screen,false) && activate(0xFF,true);
    wait_hook=NULL;
    uint32_t end=rtos_get_time();
    BK_LOGI("ink","EPBASE=%u,%u,%u,%u,%u\r\n",(unsigned)started,
        (unsigned)(started-stock_finished),glass_photo,(unsigned)ok,(unsigned)(end-started));
    if(!ok){
        base_disabled=true;
        blocked=board_level(PIN_EPD_BUSY);
        shutdown_panel(false);
        return true;
    }
    factory_lut_at=started;
    online_lut=true;
    stock_finished=end;
    stock_gap=4500u;
    if(base_usb)idle_at=cache_until=end+USB_CACHE_MS;
    if(stock_passes<STOCK_PASS_LIMIT)stock_passes++;
    if(base_release)shutdown_panel(true);
    return true;
}

uint32_t epd_service(uint32_t now,bool stop)
{
    if(powered && !stop && hot && !fast_play && badge_due(now,idle_at) &&
       !badge_due(now,cache_until)){
        /* Power off the analog stages on their own short deadline. For
         * human-paced page turns keep only the digital side powered
         * (typically 2.1 s, extended for awake readers). Reload the waveform
         * on wake. The game and low voltage cutoff retain no such lease. */
        if(activate(0x03,false)){
            hot=false;
            idle_at=cache_until;
            now=rtos_get_time();
        }else shutdown_panel(false);
    }
    if(powered && (stop || badge_due(now,idle_at)))shutdown_panel(true);
    return powered?remaining_ms(now,idle_at):UINT32_MAX;
}
/* Keeping the SPI pins mapped prevents the low-voltage suspend path.
 * The extended battery deadline therefore applies only when Wi-Fi
 * independently requires a short wait. Revoke it before a longer wait. */
uint32_t epd_before_wait(uint32_t now,bool allow_awake_cache)
{
    return epd_service(now,awake_cache && !allow_awake_cache);
}
/* The cold and still-powered paths restore the very same registers.
 * R12h resets the command parameters, not the two RAM planes (SSD1677
 * p.25). Neither path reuses their pixels for a full refresh. */
static bool panel_registers(void)
{
    if(!command(0x12,NULL,0))return false;
    rtos_delay_milliseconds(10);
    const uint8_t soft[]={0xAE,0xC7,0xC3,0xC0,0x80},gate[]={0xDF,1,2};
    return ready(false,true) && reg(0x18,0x80) && command(0x0C,soft,5) &&
        command(0x01,gate,3) && reg(0x11,3);
}
static bool startup(void)
{
    if(!sent && rtos_init_semaphore(&sent,1)!=BK_OK)return false;
    rtos_get_semaphore(&sent,0);
    if(bk_spi_driver_init()!=BK_OK)return false;
    powered=true;
    board_output(PIN_EPD_EN,true);
    rtos_delay_milliseconds(20);
    spi_config_t cfg={.role=SPI_ROLE_MASTER,.bit_width=SPI_BIT_WIDTH_8BITS,
        .polarity=SPI_POLARITY_LOW,.phase=SPI_PHASE_1ST_EDGE,.wire_mode=SPI_4WIRE_MODE,
        .baud_rate=PANEL_SPI_HZ,.bit_order=SPI_MSB_FIRST};
    bus=bk_spi_init(SPI_ID_1,&cfg)==BK_OK;
    if(!bus || gpio_dev_map(PIN_EPD_SCK,GPIO_DEV_SPI1_SCK)!=BK_OK ||
       gpio_dev_map(PIN_EPD_MOSI,GPIO_DEV_SPI1_MOSI)!=BK_OK ||
       bk_spi_register_tx_finish_isr(SPI_ID_1,tx_done,NULL)!=BK_OK)return false;
    board_output(PIN_EPD_CS,true);
    board_output(PIN_EPD_DC,false);
    board_input(PIN_EPD_BUSY);
    board_output(PIN_EPD_RST,true);rtos_delay_milliseconds(10);
    set_pin(PIN_EPD_RST,false);rtos_delay_milliseconds(2);
    set_pin(PIN_EPD_RST,true);rtos_delay_milliseconds(12);
    if(!ready(false,true)){blocked=true;return false;}
    return panel_registers();
}

/* A band is one x byte on the panel, eight portrait rows. Minimise
 * transmitted bytes + fixed window cost. A greedy union can fill all
 * the whitespace between lines, then overflow on the page counter.
 * At most 5050 candidates per pass, much fewer for a moving sprite.
 * Raise the merge cost when fragmentation exceeds our stack budget. */
#ifndef INK_WINDOW_COST
#define INK_WINDOW_COST 192u
#endif
#if INK_WINDOW_COST<1 || INK_WINDOW_COST>2048
#error Invalid window cost
#endif
typedef struct { uint16_t index,lo,hi; } span_t;
static unsigned arrange(const span_t *span,unsigned n,area_t *out,unsigned *bytes,unsigned limit)
{
    if(!n){*bytes=0;return 0;}
    uint32_t cost[101];
    uint8_t from[101];
    cost[0]=0;
    /* For a pair of isolated changes avoid long slivers of white
     * pixels. There are at most two address changes per group here. */
    unsigned overhead=(n<=2 && INK_WINDOW_COST>48)?48:INK_WINDOW_COST;
    /* Any subdivision has to write at least the sum of the band
     * widths and pay at least two command overheads. For a dense
     * window the single rectangle is already optimal. */
    unsigned min_bytes=0,min_x=480,max_x=0;
    for(unsigned i=0;i<n;i++){
        min_bytes+=span[i].hi-span[i].lo;
        if(min_x>span[i].lo)min_x=span[i].lo;
        if(max_x<span[i].hi)max_x=span[i].hi;
    }
    unsigned depth=span[n-1].index+1u-span[0].index;
    unsigned solid=depth*(max_x-min_x);
    if(solid<=min_bytes+overhead){
        *bytes=solid;
        if(solid>=BADGE_FB_SIZE)return 0;
        *out=(area_t){792u-span[n-1].index*8u,480u-max_x,depth*8u,max_x-min_x};
        return 1;
    }
    for(;;){
        unsigned total=0;
        for(unsigned end=1;end<=n;end++){
            unsigned bottom=span[end-1].index+1,lo=480,hi=0;
            cost[end]=UINT32_MAX;
            total+=span[end-1].hi-span[end-1].lo;
            unsigned lower=total;
            for(unsigned j=end;j;){
                const span_t *b=span+(--j);
                if(b->lo<lo)lo=b->lo;
                if(b->hi>hi)hi=b->hi;
                uint32_t frame=(bottom-b->index)*(hi-lo)+overhead;
                /* The covered area grows by at least the width just
                 * removed from the prefix bound. No earlier split can
                 * beat this lower bound. */
                lower-=b->hi-b->lo;
                if(frame+lower>cost[end])break;
                if(cost[j]+frame<=cost[end]){
                    cost[end]=cost[j]+frame;from[end]=(uint8_t)j;
                }
            }
        }
        unsigned count=0;
        for(unsigned e=n;e;e=from[e])count++;
        if(count<=limit){
            *bytes=cost[n]-count*overhead;
            if(*bytes+(count-1u)*INK_WINDOW_COST>=BADGE_FB_SIZE){
                *bytes=BADGE_FB_SIZE;return 0;
            }
            for(unsigned e=n;e;){
                unsigned a=from[e],last=span[e-1].index,lo=480,hi=0;
                for(unsigned j=a;j<e;j++){
                    if(span[j].lo<lo)lo=span[j].lo;
                    if(span[j].hi>hi)hi=span[j].hi;
                }
                *out++=(area_t){792-last*8,480-hi,(last+1-span[a].index)*8,hi-lo};
                e=a;
            }
            return count;
        }
        overhead*=2;
    }
}
/* A panel can swap the RAM planes at activation (OTP ping-pong).
 * 24h must cover PREVIOUS + CURRENT changes (it may still hold the
 * earlier image). 26h needs only PREVIOUS. Every other 26h byte
 * already equals the displayed image, with or without a RAM swap.
 * Cold starts and full clears always seed both complete planes. */
/* Motion changes mostly fall in two small groups. Keep the near and far
 * spans separate in the playfield so the empty space between the animal
 * and an approaching rock need not cross SPI. A normal frame still
 * retires both groups, and the first sprite also retires the full HUD. */
static inline uint32_t diff_word(const uint8_t *a,const uint8_t *b)
{
    uint32_t x,y;
    memcpy(&x,a,4);
    memcpy(&y,b,4);
    return x^y;
}
static inline uint32_t msb_left(uint32_t bits)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
    return bits;
#else
    return __builtin_bswap32(bits);
#endif
}
static __attribute__((always_inline)) inline uint32_t column_bits(const uint8_t *a,const uint8_t *b)
{
    return diff_word(a,b)|diff_word(a+60,b+60)|diff_word(a+120,b+120)|diff_word(a+180,b+180)|
      diff_word(a+240,b+240)|diff_word(a+300,b+300)|diff_word(a+360,b+360)|diff_word(a+420,b+420);
}

/* Each 32-bit word covers four consecutive source bytes. OR the XOR
 * differences across all eight rows in a native band. After normalizing
 * to MSB-left order, the outer set bits give the exact gate range. For
 * the sprite split the word spanning columns 128..159 is masked on both
 * sides. No reads before or after a source row, even at the last band. */
static band_t scan_rows(const uint8_t *next,unsigned i,unsigned x0,unsigned x1)
{
    const uint8_t *a=shown+i*480u,*b=next+i*480u;
    unsigned first=x0/4u,last=(x1-1u)/4u;
    uint32_t lhs=UINT32_MAX>>((x0&3u)*8u);
    uint32_t rhs=UINT32_MAX<<(((4u-x1)&3u)*8u);
    uint32_t head,tail=0;
    for(;;){
        head=msb_left(column_bits(a+first*4,b+first*4))&lhs;
        if(first==last)head&=rhs;
        if(head)break;
        if(first==last)return (band_t){0};
        lhs=UINT32_MAX;
        first++;
    }
    while(last!=first){
        tail=msb_left(column_bits(a+last*4,b+last*4))&rhs;
        if(tail)break;
        rhs=UINT32_MAX;
        last--;
    }
    if(last==first)tail=head;
    return (band_t){(uint16_t)(first*32u+(unsigned)__builtin_clz(head)),
        (uint16_t)((last+1u)*32u-(unsigned)__builtin_ctz(tail))};
}

static void join_band(span_t *span,unsigned *n,unsigned row,band_t a,band_t b)
{
    if(!a.hi)a=b;
    else if(b.hi){
        if(b.lo<a.lo)a.lo=b.lo;
        if(b.hi>a.hi)a.hi=b.hi;
    }
    if(a.hi)span[(*n)++]=(span_t){(uint8_t)row,a.lo,a.hi};
}
static unsigned changes(const uint8_t *next,area_t *out,unsigned *bytes,bool sprites,band_t *changed)
{
    unsigned count=0,other=0;
    bool dirty=false;
    span_t span[BANDS],far[FAR_BANDS];
    *bytes=0;
    for(unsigned i=0;i<BANDS;i++){
        bool stage=i>=STAGE_FIRST && i<STAGE_END;
        if(!sprites || stage){
            changed[i]=scan_rows(next,i,0,sprites?18:60);
            if(changed[i].hi)dirty=true;
        }
        if(stage){
            unsigned j=BANDS+i-STAGE_FIRST;
            if(sprites){
                changed[j]=scan_rows(next,i,18,60);
                if(changed[j].hi)dirty=true;
            }
            join_band(far,&other,i,changed[j],previous[j]);
        }
        join_band(span,&count,i,changed[i],previous[i]);
    }
    if(!dirty)return 0;
    unsigned primary=count?arrange(span,count,out,bytes,other?MAX_WINDOWS-4:MAX_WINDOWS):0;
    if(*bytes==BADGE_FB_SIZE || !other)return primary;
    unsigned extra=0;
    unsigned secondary=arrange(far,other,out+primary,&extra,MAX_WINDOWS-primary);
    *bytes+=extra;
    if(*bytes>=BADGE_FB_SIZE){*bytes=BADGE_FB_SIZE;return 0;}
    return primary+secondary;
}
/* A single source band can touch the two columns of numeric fields
 * on the same row. Its outside bounds then include a wide clean gap.
 * Compare a second plan with a seam down the middle. Only optimize
 * when both RAM planes were seeded or repaired: a previous delta must
 * never disappear just because the new frame has no bits there.
 * Preserve the original band list for the final controller range. */
enum { MIRROR_LIMIT=10, MIRROR_BYTES=8192 };
static unsigned compact_sample(const uint8_t *next,const band_t *changed,
                               area_t *out,unsigned *bytes,unsigned count)
{
    if(!count || *bytes<=INK_WINDOW_COST || *bytes>BADGE_FB_SIZE/2u)return count;
    for(unsigned i=0;i<DIRTY_BANDS;i++)if(previous[i].hi)return count;
    enum { CUT=BADGE_W/2 };
    _Static_assert(CUT%8==0,"byte seam");
    area_t pair[MIRROR_LIMIT];
    span_t spans[BANDS];
    unsigned made=0,total=0;
    for(unsigned side=0;side<2;side++){
        unsigned n=0,part=0;
        for(unsigned i=0;i<BANDS;i++){
            band_t b=changed[i];
            if(!b.hi || (side?b.hi<=CUT:b.lo>=CUT))continue;
            if(b.lo<CUT && b.hi>CUT)
                b=scan_rows(next,i,side?CUT/8u:0u,side?BADGE_W/8u:CUT/8u);
            if(b.hi)spans[n++]=(span_t){(uint16_t)i,b.lo,b.hi};
        }
        if(!n)return count;
        unsigned limit=side?MIRROR_LIMIT-made:MIRROR_LIMIT-1u;
        unsigned windows=arrange(spans,n,pair+made,&part,limit);
        if(!windows || part>=*bytes-total)return count;
        total+=part;made+=windows;
    }
    if(total>MIRROR_BYTES || total+made*INK_WINDOW_COST>=*bytes+count*INK_WINDOW_COST)
        return count;
    *bytes=total;
    memcpy(out,pair,made*sizeof *out);
    return made;
}
/* Intersect a planned 24h window with the dirty area left over from
 * the previous activation. A compact box per window lets 26h and
 * 24h still share their address range when the savings are small.
 * Previous sprites may straddle the fixed split at column 144, even
 * on the first non-game frame. Work in source pixel columns. */
static area_t prior_box(area_t a)
{
    unsigned first=(800-a.x-a.w)/8u,end=(800-a.x)/8u;
    unsigned left=480-a.y-a.h,right=480-a.y;
    unsigned top=BANDS,bottom=0,lo=480,hi=0;
    for(unsigned i=first;i<end;i++){
        unsigned groups=(i>=STAGE_FIRST && i<STAGE_END)?2u:1u;
        for(unsigned g=0;g<groups;g++){
            unsigned j=g?BANDS+i-STAGE_FIRST:i;
            unsigned l=previous[j].lo,h=previous[j].hi;
            if(l<left)l=left;
            if(h>right)h=right;
            if(l<h){
                if(top>i)top=i;
                bottom=i+1;
                if(l<lo)lo=l;
                if(h>hi)hi=h;
            }
        }
    }
    if(!bottom)return (area_t){0};
    area_t b={800-bottom*8u,480-hi,(bottom-top)*8u,hi-lo};
    unsigned setup=((b.w!=a.w)+(b.h!=a.h))*(INK_WINDOW_COST/2u);
    return b.w*b.h/8u+setup<a.w*a.h/8u?b:a;
}
/* The SSD1677 RAM window is an address range. Do not assume that
 * limiting it also isolates the electric field outside the rectangle.
 * Only select this range if every bit which changed is inside it. */
static area_t sample_range(const band_t *bands)
{
    unsigned a=BANDS,b=0,left=480,right=0;
    for(unsigned i=0;i<BANDS;i++)if(bands[i].hi){
        if(i<a)a=i;
        b=i+1;
        if(left>bands[i].lo)left=bands[i].lo;
        if(right<bands[i].hi)right=bands[i].hi;
    }
    if(!b)return screen;
    return (area_t){800-b*8,480-right,(b-a)*8,right-left};
}
static bool window(area_t a,const area_t *prior)
{
    unsigned x=a.x+a.w-1,y=a.y+a.h-1;
    const uint8_t xx[]={a.x,a.x>>8,x,x>>8},yy[]={a.y,a.y>>8,y,y>>8};
    /* The cursor is set explicitly for both planes. The address
     * range, once programmed, persists until the next window command. */
    bool same_x=prior && prior->x==a.x && prior->w==a.w;
    bool same_y=prior && prior->y==a.y && prior->h==a.h;
    return (same_x || command(0x44,xx,4)) && (same_y || command(0x45,yy,4));
}

static bool origin(area_t a)
{
    const uint8_t x0[]={a.x,a.x>>8},y0[]={a.y,a.y>>8};
    return command(0x4E,x0,2) && command(0x4F,y0,2);
}
static bool position(area_t a)
{
    return window(a,NULL) && origin(a);
}
/* The last data window can be unrelated to the refresh rectangle.
 * Follow OSPTEK: set both limits AND counters immediately before R21h.
 * This does not assume the panel drives only the addressed rectangle. */
static bool stock_range(area_t a,bool full)
{
    const uint8_t ctrl[]={full?0x40:0,0};
    return reg(0x3C,full?1:0x80) && position(a) && command(0x21,ctrl,sizeof ctrl);
}

/* Convert an 8x8 portrait tile to eight native bytes. Source bits run
 * toward decreasing Y. Transpose in registers rather than re-reading
 * each PSRAM byte eight times. Only native X needs byte alignment. */
static uint64_t tile(const uint8_t *p)
{
    uint32_t upper=((uint32_t)p[0]<<24)|((uint32_t)p[-60]<<16)|((uint32_t)p[-120]<<8)|p[-180];
    uint32_t lower=((uint32_t)p[-240]<<24)|((uint32_t)p[-300]<<16)|((uint32_t)p[-360]<<8)|p[-420];
    /* White tiles are invariant under transpose. */
    if((upper&lower)==UINT32_MAX)return UINT64_MAX;
    uint64_t z=((uint64_t)upper<<32)|lower;
    uint64_t x=(z^(z>>7))&UINT64_C(0x00aa00aa00aa00aa);
    z^=x^(x<<7);
    x=(z^(z>>14))&UINT64_C(0x0000cccc0000cccc);
    z^=x^(x<<14);
    x=(z^(z>>28))&UINT64_C(0x00000000f0f0f0f0);
    return z^x^(x<<28);
}
/* Only mirror() may borrow the preceding native bytes. The two
 * transfers are adjacent and use an identical window; their only
 * intervening writes are the cursor and command registers. */
static bool transfer_plane(uint8_t cmd,const uint8_t *pixels,area_t a,bool repeat,uint64_t invert)
{
    if(!origin(a) || !command(cmd,NULL,0))return false;
    set_pin(PIN_EPD_DC,true);
    set_pin(PIN_EPD_CS,false);
    unsigned pitch=a.w/8,used=0;
    bool fits=pitch*a.h<=sizeof tx;
    uint8_t *chunk=tx;
    /* Recompute the same SPI boundaries on both passes. In particular,
     * a short last group can spill into a second transaction even for
     * rectangles smaller than TX_LIMIT. Large planes stream as before. */
    unsigned columns=repeat && fits?0u:pitch;
    bool ok=true;
    unsigned end=a.y+a.h;
    for(unsigned y=a.y;y<end;){
        unsigned base=(799-a.x)*60+59-y/8;
        unsigned skip=y&7u;
        unsigned n=8u-skip;
        if(n>end-y)n=end-y;
        for(unsigned x=0;x<columns;x++){
            uint64_t z=tile(pixels+base-x*480)^invert;
            uint8_t *q=chunk+used+x;
            /* Interior tiles need neither variable shifts nor a byte loop. */
            if(n==8u){
                q[0]=(uint8_t)z;
                q[pitch]=(uint8_t)(z>>8);
                q[2*pitch]=(uint8_t)(z>>16);
                q[3*pitch]=(uint8_t)(z>>24);
                q[4*pitch]=(uint8_t)(z>>32);
                q[5*pitch]=(uint8_t)(z>>40);
                q[6*pitch]=(uint8_t)(z>>48);
                q[7*pitch]=(uint8_t)(z>>56);
            }else{
                z>>=skip*8u;
                for(unsigned j=0;j<n;j++){
                    q[j*pitch]=(uint8_t)z;
                    z>>=8;
                }
            }
        }
        used+=pitch*n;
        y+=n;
        if(used+pitch*8>TX_LIMIT || y==end){
            if(!send(chunk,used)){ok=false;break;}
            if(fits)chunk+=used;
            used=0;
        }
    }
    set_pin(PIN_EPD_CS,true);
    return ok;
}

static bool write_plane(uint8_t cmd,const uint8_t *pixels,area_t a)
{
    return transfer_plane(cmd,pixels,a,false,0);
}
static bool mirror(const uint8_t *pixels,area_t a)
{
    return transfer_plane(0x26,pixels,a,false,0) && transfer_plane(0x24,pixels,a,true,0);
}

/* Short room-temperature experiment. Volatile waveform RAM ONLY.
 * Plane 26 = old, 24 = new. 00/11 stay at rest. Equal-length opposite
 * pulses for 01/10 and one neutral settling phase. Keep factory VGH,
 * VSH, VSL and VCOM. Never program OTP or forge the temperature. */
static bool load_motion(unsigned length,bool conditioned)
{
    if(!length || (conditioned && length!=16u))return false;
    uint8_t pulse[LUT_BYTES]={0};
    pulse[10]=0x80; /* black -> white */
    pulse[20]=0x40; /* white -> black */
    pulse[50]=(uint8_t)length;
    pulse[51]=1;
    if(conditioned){
        /* SSD1677, WS0 A/B/C/D. Two short opposite phases then the
         * regular 16+1 pair. Only changed pixels see the prep pair.
         * Opposite directions mirror each other. TP is a digital
         * duration code, not measured charge, time or reflectance. */
        pulse[10]=0x98;  /* 10 01 10 00 */
        pulse[20]=0x64;  /* 01 10 01 00 */
        pulse[50]=2;pulse[51]=2;pulse[52]=16;pulse[53]=1;
    }
    memset(pulse+100,0x86,5);
    if(!online_lut && !activate(0xB9,false))return false;
    online_lut=true;
    return command(0x32,pulse,sizeof pulse);
}

/* USB gallery and book settling. Seed both RAM planes with what
 * actually reached the glass, as in OSPTEK's write-image-again path.
 * One call touches at most four native bytes on each of 480 gates.
 * Never activate a waveform, extend a lease, or block a page turn on
 * the whole image. A subsequent request can arrive between any two
 * stripes: previous[] retains precisely the bands still owed to R26.
 * No SPI or framebuffer ownership outside the UI task. */
uint32_t epd_idle_sync(uint32_t now)
{
    const unsigned rest=repair.prose?10u:28u;
    if(!repair.armed)return UINT32_MAX;
    if(!primed || !powered || !bus || !synced || !shown || hot || custom ||
       base_pending || remaining_ms(now,idle_at)<16u){
        repair.armed=false;
        return UINT32_MAX;
    }
    if(!badge_due(now,repair.due))return remaining_ms(now,repair.due);
    uint32_t start=panel_us();
    unsigned i=repair.first;
    while(i<BANDS && !previous[i].hi)i++;
    if(i==BANDS){repair.armed=false;return UINT32_MAX;}
    if(!repair.stripes && badge_crc32(shown,BADGE_FB_SIZE)!=shown_crc){
        shutdown_panel(false);
        BK_LOGI("ink","EPFIX=%u,0,0,0,0,0\r\n",(unsigned)now);
        return UINT32_MAX;
    }
    unsigned lo=480,hi=0,last=i+STRIPE_WIDTH;
    if(last>BANDS)last=BANDS;
    /* Prose has regular blank leading. Splitting at the first empty
     * eight-row band avoids mirroring the leading between two lines. */
    if(repair.prose)for(unsigned j=i+1;j<last;j++)if(!previous[j].hi){last=j;break;}
    for(unsigned j=i;j<last;j++)if(previous[j].hi){
        if(previous[j].lo<lo)lo=previous[j].lo;
        if(previous[j].hi>hi)hi=previous[j].hi;
    }
    while(!previous[last-1u].hi)last--;
    area_t a={800-last*8u,480-hi,(last-i)*8u,hi-lo};
    bool ok=window(a,NULL) && mirror(shown,a);
    if(ok){
        memset(previous+i,0,(last-i)*sizeof *previous);
        repair.stripes++;
        repair.bytes+=a.w*a.h/4u;
        while(last<BANDS && !previous[last].hi)last++;
        repair.first=last;
        if(last==BANDS)ok=position(screen);
    }
    uint32_t dur=panel_us()-start;
    if(dur>repair.slowest)repair.slowest=dur;
    uint32_t end=rtos_get_time();
    if(!ok || last==BANDS){
        repair.armed=false;
        BK_LOGI("ink","EPFIX=%u,%u,%u,%u,%u,%u\r\n",(unsigned)repair.at,
            (unsigned)ok,repair.stripes,repair.bytes,(unsigned)(end-repair.at),
            (unsigned)repair.slowest);
        if(!ok){
            /* No master activation was attempted. Discard *both* RAM
             * planes, not the CRC-checked image already on the glass. */
            shutdown_panel(false);
            synced=badge_crc32(shown,BADGE_FB_SIZE)==shown_crc;
        }
        return UINT32_MAX;
    }
    repair.due=end+rest;
    return rest;
}

#include "osp_gray.inc"
#include "ink_gc16.h"
_Static_assert((unsigned)GC16_BYTES==BADGE_FB_SIZE && (unsigned)GC16_LUT_BYTES==LUT_BYTES,"GC16 size");
bool epd_gray_available(void){return !gray_fault;}
/* In a 16-level still the first digit always seeds both complete RAMs.
 * A pixel that is ink (0000) or paper (1111) has the same pair on all
 * five passes, even if RAM banks swap. Every other pixel belongs to
 * the rewrite region. Never trust a screen from a previous session.
 * These rectangles are for SPI only. Activation is always full glass. */
enum { GRAY_WINDOWS=6 };
static unsigned gray_regions(ink_gc16_t *g,const uint8_t *h,const uint8_t *l,
                             area_t *rects,unsigned *bytes)
{
    span_t spans[BANDS];
    unsigned n=0;
    for(unsigned band=0;band<BANDS;band++){
        unsigned lo=480,hi=0;
        for(unsigned x=0;x<480;x+=32){
            unsigned off=band*480u+x/8;
            const uint8_t *a=h+off;
            uint32_t bits=column_bits(a,l+off) | column_bits(a,g->fine[0]+off) |
                          column_bits(a,g->fine[1]+off);
            if(!bits)continue;
            bits=msb_left(bits);
            if(!hi)lo=x+(unsigned)__builtin_clz(bits);
            hi=x+32u-(unsigned)__builtin_ctz(bits);
        }
        if(hi)spans[n++]=(span_t){band,lo,hi};
    }
    unsigned count=arrange(spans,n,rects,bytes,GRAY_WINDOWS);
    if(!count && n){rects[0]=screen;return 1;}
    return count;
}

static bool gray_digit(ink_gc16_t *g,const uint8_t *h,const uint8_t *l,
                       unsigned bit,const area_t *rects,unsigned count)
{
    if(!count)return true;
    for(unsigned plane=0;plane<2;plane++){
        ink16_mask(g,h,l,bit+1u-plane);
        const area_t *prior=plane?&rects[count-1]:&screen;
        for(unsigned i=0;i<count;i++){
            if(!window(rects[i],prior) ||
               !write_plane(plane?0x24:0x26,g->mask,rects[i]))return false;
            prior=rects+i;
        }
    }
    return true;
}

/* OSPTEK EPD0426A02 reference epd_ssd1677_purge_ghost:
 * solid black and then white using full factory updates. Stream the
 * constant bytes through the normal SPI buffer, no spare 48 kB frame.
 * This helper never changes the logical previous image. Only a later
 * completed target frame may restore trusted history. */
static bool paper_plane(uint8_t reg_id)
{
    if(!origin(screen) || !command(reg_id,NULL,0))return false;
    set_pin(PIN_EPD_DC,true);
    set_pin(PIN_EPD_CS,false);
    bool ok=true;
    for(unsigned left=BADGE_FB_SIZE;left;){
        unsigned n=left>TX_LIMIT?TX_LIMIT:left;
        if(!send(tx,n)){ok=false;break;}
        left-=n;
    }
    set_pin(PIN_EPD_CS,true);
    return ok;
}
static bool paper_purge(bool require_usb)
{
    bool ok=true;
    unsigned completed=0;
    uint32_t at=rtos_get_time();
    for(unsigned pass=0;pass<2 && ok;pass++){
        memset(tx,pass?0xff:0,TX_LIMIT);
        ok=(!require_usb || !board_level(PIN_USB_PRESENT_N)) &&
           position(screen) && paper_plane(0x26) && paper_plane(0x24) &&
           stock_range(screen,true) &&
           (!require_usb || !board_level(PIN_USB_PRESENT_N)) && activate(0xF7,true);
        if(ok){
            completed++;
            /* Leave the next load at the normal temperature and gate
             * setup. Do not issue any command after missing BUSY. */
            ok=panel_registers();
        }
    }
    BK_LOGI("ink","EPPURGE=%u,%u,%u,%u\r\n",(unsigned)at,completed,
        (unsigned)(rtos_get_time()-at),(unsigned)ok);
    (void)at;(void)completed;
    return ok;
}

/* Similar split to Adafruit_SSD1677::update(), with this panel's
 * existing stock initialization. A GC16 level's high bit is a clean
 * 0..7 / 8..15 split of the *destination*, including its surrounding
 * text. Never reuse the current display, a dithered approximation or
 * one of the duration digits as the B/W frame. No extra framebuffer.
 * Both planes must be written again in full on digit zero. */
static bool gray_baseline(const uint8_t *high)
{
    uint32_t at=rtos_get_time();
    bool ok=!board_level(PIN_USB_PRESENT_N) &&
        position(screen) && mirror(high,screen) && stock_range(screen,true) &&
        !board_level(PIN_USB_PRESENT_N) && activate(0xf7,true) &&
        !board_level(PIN_USB_PRESENT_N) && panel_registers();
    BK_LOGI("ink","EP16BW=%u,%u,%u\r\n",(unsigned)at,
        (unsigned)(rtos_get_time()-at),(unsigned)ok);
    (void)at;
    return ok;
}

/* Cold-started, volatile full-frame LUTs. Both memories are intensity
 * selectors and cannot stand in for a subsequent B/W comparison.
 * Do not change the gate, source or VCOM settings between gray modes. */
static bool gray_session(const uint8_t *high,const uint8_t *low,ink_gc16_t *extra,
                         bool force,epd_idle_fn poll)
{
    full_completed=rapid_completed=continued_only=false;
    if(!high || !low || gray_fault || (blocked && board_level(PIN_EPD_BUSY)))return false;
    uint32_t hi=badge_crc32(high,BADGE_FB_SIZE),lo=badge_crc32(low,BADGE_FB_SIZE);
    if(!extra && !force && gray_glass && !gray_deep &&
       hi==gray_high_crc && lo==gray_low_crc)return true;
    uint32_t start=rtos_get_time(),elapsed=0;
    blocked=false;
    wait_hook=poll;
    epd_service(start,true);
    synced=unchecked=base_pending=repair.armed=picture_outstanding=false;
    home.active=false;
    gray_glass=true;gray_deep=extra!=NULL;
    glass_photo=0;
    static const uint8_t update[]={0,0};
    area_t rects[GRAY_WINDOWS];
    unsigned bytes=0,count=extra?gray_regions(extra,high,low,rects,&bytes):0;
    bool baseline=extra && force;
    gray_more=extra!=NULL;
    bool ok=startup();
    if(ok && baseline)ok=gray_baseline(high);
    uint32_t prepared=rtos_get_time();
    /* SSD1677 Rev 1.0 p.33: VBD selects a waveform row independently
     * of display RAM. OSPTEK 4G inverts both planes (paper = LUT0).
     * GC16 sends 63 = 333 in base four, so paper selects LUT3 in
     * every pass. Reusing LUT0 there turns the physical border black. */
    const uint8_t paper_row=extra?3u:0u;
    if(ok)ok=reg(0x3C,paper_row);
    bool rails=false;
    unsigned completed=0,total=extra?GC16_N:1u;
    for(unsigned pass=0;pass<total && ok;pass++){
        uint8_t wave[GC16_LUT_BYTES];
        if(extra)ink16_lut(wave,pass);
        gray_more=pass+1<total; /* keep the render clock until the last pair */
        ok=position(screen) && command(0x32,extra?wave:osp_gray_ws,sizeof osp_gray_ws);
        if(!pass)ok=ok && reg(0x03,OSP_GRAY_GATE) &&
            command(0x04,osp_gray_source,sizeof osp_gray_source) && reg(0x2C,OSP_GRAY_VCOM);
        if(!ok)break;
        if(extra){
            unsigned bit=ink16_shift(pass);
            ok=gray_digit(extra,high,low,bit,pass?rects:&screen,pass?count:1u);
        }else{
            /* Factory 4G numbers its rows in the opposite direction. */
            ok=transfer_plane(0x26,high,screen,false,UINT64_MAX) &&
               transfer_plane(0x24,low,screen,false,UINT64_MAX);
        }
        /* SSD1677 R22h: keep the clock and analog supply only within
         * this one five-digit transaction. Do not rewrite the RAM or
         * volatile LUT during BUSY. Preserve OSPTEK's C0/C7 for 4G. */
        if(ok && !pass){
            if(extra && board_level(PIN_USB_PRESENT_N)){ok=false;break;}
            ok=activate(0xC0,false);
            rails=ok && extra;
        }
        ok=ok && position(screen) && command(0x21,update,sizeof update);
        if(!ok)break;
        if(extra && board_level(PIN_USB_PRESENT_N)){
            if(!board_level(PIN_EPD_BUSY))activate(0x03,false);
            ok=false;break;
        }
        uint32_t drive=rtos_get_time();
        ok=activate(extra?0x04:0xC7,true);
        uint32_t dt=rtos_get_time()-drive;
        elapsed+=dt;
        if(ok)completed++;
        if(extra)BK_LOGI("ink","EP16PASS=%u,%u,%u,%u\r\n",pass,
                          (unsigned)ink16_shift(pass),(unsigned)dt,(unsigned)ok);
    }
    if(ok && rails)ok=activate(0x03,false);
    gray_more=false;
    if(ok){
        gray_high_crc=hi;gray_low_crc=lo;
        needs_clean=false;erased_total=0;fast_play=false;
        full_completed=true;
    }else{
        /* No automatic retry of a failed custom preset on this boot. */
        gray_fault=true;
        if(powered && board_level(PIN_EPD_BUSY))blocked=true;
    }
    shutdown_panel(ok);
    wait_hook=NULL;
    if(extra){
        BK_LOGI("ink","EP16IO=%u,%u,%u,%u,%u\r\n",
            (unsigned)start,baseline?2u:0u,(unsigned)(prepared-start),count,bytes);
        BK_LOGI("ink","EP16=%u,%08x,%08x,%08x,%u,%u,%u,%u\r\n",
            (unsigned)start,(unsigned)hi,(unsigned)lo,
            (unsigned)badge_crc32(extra->fine,sizeof extra->fine),completed,
            (unsigned)elapsed,(unsigned)(rtos_get_time()-start),(unsigned)ok);
    }else{
        BK_LOGI("ink","EP4=%u,%08x,%08x,%u,%u,%u\r\n",(unsigned)start,(unsigned)hi,
                (unsigned)lo,(unsigned)elapsed,(unsigned)(rtos_get_time()-start),(unsigned)ok);
    }
    (void)elapsed;(void)completed;(void)prepared;
    return ok;
}
bool epd_present_gray_poll(const uint8_t *high,const uint8_t *low,bool force,epd_idle_fn poll)
{
    return gray_session(high,low,NULL,force,poll);
}
bool epd_present_gc16_poll(const uint8_t *high,const uint8_t *low,ink_gc16_t *extra,bool with_baseline,epd_idle_fn poll)
{
    if(!extra || board_level(PIN_USB_PRESENT_N))return false;
    return gray_session(high,low,extra,with_baseline,poll);
}

bool epd_present(const uint8_t *pixels,unsigned policy)
{
    const bool purge=(policy&EPD_PURGE)!=0;
    const bool assess=(policy&EPD_DWELL)!=0;
    if(purge && policy!=(EPD_CLEAN|EPD_PURGE))return false;
    policy&=~(EPD_PURGE|EPD_DWELL);
    base_pending=false;
    if(gray_glass)policy=(policy&~(EPD_RAPID|EPD_PHASE|EPD_PLAY|EPD_SPRITES))|EPD_CLEAN;
    const bool request_base=(policy&EPD_BASE_PASS) && !(policy&(EPD_RAPID|EPD_PLAY));
    policy&=~EPD_BASE_PASS;
    full_completed=rapid_completed=continued_only=false;
    if(blocked && board_level(PIN_EPD_BUSY))return false;
    blocked=false;
    uint32_t start=rtos_get_time(),drive=0,elapsed=0;
    uint32_t entry=panel_us(),begin=0,finish=0;
    unsigned gear=(policy>>EPD_GEAR_SHIFT)&7u;
    unsigned text=policy&(EPD_STREAM|EPD_LIGHT);
    bool burst=(policy&EPD_BURST)!=0;
    bool usb=burst && (policy&EPD_USB_CACHE) && !(policy&EPD_PLAY);
    bool reading=usb && (policy&EPD_USB_READ);
    bool play=(policy&EPD_PLAY)!=0;
    unsigned photo=policy&(EPD_PHOTO_INDEX|EPD_PHOTO_FULL);
    bool trace_return=(policy&EPD_RETURN)!=0;
    const bool sample=(policy&EPD_SENSOR) && !photo && !(policy&(EPD_PLAY|EPD_RAPID));
    const bool prose=(policy&EPD_PROSE) && !sample && !photo &&
        !(policy&(EPD_RAPID|EPD_PLAY|EPD_CLEAN));
    const bool passive=sample && (policy&EPD_PASSIVE) && !glass_photo;
    policy&=~(EPD_SENSOR|EPD_PASSIVE);
    policy&=~EPD_RETURN;
    bool photo_edge=photo!=glass_photo;
    /* A gallery destination with trusted history uses a single stock
     * difference drive, including dense slides. Never select a short LUT
     * here, even during a quick-page session. Retire the picture once
     * when returning to text. Explicit clean and lost history still win. */
    const bool leaving_photo=glass_photo && !photo;
    if(photo)policy&=~EPD_RAPID;
    bool rapid=(policy&EPD_RAPID)!=0 && !leaving_photo;
    /* Inspect the actual previous/current bits before deciding which LUT
     * to use. A full recovery below still wins on a corrupt history.
     * Motion is already confined to a separately approved short session. */
    ink_delta_t ink={0};
    if(rapid && !play && shown && synced){
        ink=ink_delta(shown,pixels);
        text=ink_text(ink,text);
        if(ink_factory(ink,policy))rapid=false;
    }
    unsigned steps=(play && rapid && burst && (policy&EPD_PHASE))?ink_rounds(gear):1u;
    /* Reuse one lazy PSRAM allocation. If unavailable stay on the
     * one-pass LUT for this session. No short pulse without history. */
    if(steps>1u && !phase && !phase_unavailable){
        phase=psram_malloc(sizeof *phase);
        phase_unavailable=!phase;
    }
    if(!phase)steps=1u;
    unsigned want=steps>1u?steps:0u;
    bool force=leaving_photo || (policy&EPD_CLEAN) || (needs_clean && (!rapid || phase_n!=want));
    /* A stock FF/CF has already stopped the analog supply and clock.
     * For a USB air maintenance pass or a completed photo -> home
     * transition, a still-live controller can return to F7 by software
     * reset. Explicit manual clean, fast modes, incomplete repair, CRC
     * failure, sleep, battery and busy controllers retain cold startup. */
    bool may_reset=sample && usb && request_base && (passive ||
        (leaving_photo && !(policy&EPD_CLEAN))) && !needs_clean &&
        !rapid && !phase_n && !hot && !custom && primed && online_lut &&
        powered && bus && synced && !unchecked && shown && !repair.armed &&
        !badge_due(start,cache_until);
    epd_service(start,(force && !may_reset) || (powered && custom!=rapid));
    /* The last BUSY cycle is over. Within one still-powered burst the
     * previous planes are valid even across a game/text LUT change.
     * Always compare the entire framebuffer on that first transition. */
    bool same_burst=hot && rapid && primed && synced;
    bool continuous=same_burst && play && fast_play;
    bool sprites=continuous && (policy&EPD_SPRITES);
    /* Within a single continuous motion burst the UI task owns both
     * buffers. Never trust an unchecked PSRAM image after power loss,
     * sleep, idle expiry or a transition back to the factory waveform. */
    if(!shown)shown=psram_malloc(BADGE_FB_SIZE);
    if(!shown || (synced && !(same_burst && fast_play) && (unchecked ||
            badge_crc32(shown,BADGE_FB_SIZE)!=shown_crc)))synced=false;
    bool full=force || !synced || (phase_n && !same_burst);
    /* All comparisons, dirty windows, RAM mirrors and CRCs describe
     * the actual glass coordinates, also on intervening partials. */
    uint8_t *canvas=home_canvas;
    const bool placeable=sample && canvas && canvas==pixels && ink_inset(canvas);
    ink_home_t next=home;
    if(!placeable)next.active=false;
    else if(!next.active)next=(ink_home_t){.active=true,.since=start};
    else if(next.place)ink_place(canvas,0,next.place);
    /* Keep the same old/new comparison for everyday pages. Neither a
     * lone UI tick nor the timer itself may request a corrective frame. */
    ink_check_t fixed={0};
    bool track=synced && !gray_glass && !needs_clean && !purge && !photo &&
        !glass_photo && !play && !(policy&EPD_RAPID);
    if(track)ink=ink_check(&dwell,start,shown,pixels,&fixed);
    else if(!full && !rapid && !play && !(policy&EPD_RAPID))
        ink=ink_delta(shown,pixels);
    bool aged=assess && track && !full && ink_long_change(&fixed);
    if(aged)full=true;
    unsigned projected=(!full && passive)?crosses_budget(start,ink,pixels):0;
    if(projected)full=true;
    /* The old position must decide whether the ordinary full refresh
     * was due. In particular, the move cannot justify its own refresh. */
    bool moved=placeable && full && passive && assess && track &&
        (projected || (policy&EPD_CLEAN)) &&
        (uint32_t)(start-next.since)>=HOLD_SECONDS*1000u;
    if(moved){
        unsigned prev=next.place;
        next.place=(prev+1u)%HOME_PLACES;
        ink_place(canvas,prev,next.place);
        track=false;
    }
    bool turn=prose && !full && ink.flips>=PROSE_MIN_FLIPS;
    if(turn && prose_turns+1u>=PROSE_TURNS && prose_flips+ink.flips>=PROSE_BUDGET &&
       start-stock_full_at>=PROSE_REST_MS)full=true;
    ink_work_t work={0};
    if(!full && want){
        if(!phase_n)memset(phase,0,sizeof *phase);
        if(phase_n && phase_work.outside)sprites=false; /* finish the HUD too */
        /* Only pending pixels can acquire a synthetic old bit. All of
         * them were actually driven last cycle, so prior_box includes
         * them on both the swapping and non-swapping controllers. */
        work=ink_prepare(phase,shown,pixels,steps,sprites);
    }
    area_t areas[MAX_WINDOWS];
    band_t changed[DIRTY_BANDS]={{0}};
    unsigned bytes=BADGE_FB_SIZE,old_bytes=0;
    unsigned count=full?0:changes(pixels,areas,&bytes,sprites,changed);
    if(!bytes){
        /* Even an identical preview advances the page role. */
        home=next;
        glass_photo=photo;
        if(trace_return)BK_LOGI("ink","EPBOX=0,0,0,0\r\n");
        if(!burst)shutdown_panel(true);
        if(!play || !rapid)BK_LOGI("ink","paint skip\r\n");
        return true;
    }
    unsigned reset_path=0;
    if(full){
        if(may_reset && powered && synced && (force || projected) &&
           !badge_due(rtos_get_time(),cache_until) && !board_level(PIN_EPD_BUSY)){
            reset_path=leaving_photo?3u:projected?2u:1u;
            primed=online_lut=false;
        }else shutdown_panel(true);
        memset(previous,0,sizeof previous);
        rapid=false;
    }
    bool conditioned=rapid && ink_condition(ink,policy);
    unsigned plan_bytes=bytes,plan_count=count;
    if(sample && usb && primed && count)
        count=compact_sample(pixels,changed,areas,&bytes,count);
    bool local=!full && primed && count;
    if(!local){areas[0]=screen;count=1;bytes=BADGE_FB_SIZE;}
    bool warm=primed && !full;
    bool ok=false,mirrored=false;
    synced=repair.armed=false;
    if(reset_path){
        /* OSPTEK reinitializes before leaving the differential mode.
         * Keep VCI, never send 10h or assume that R12h clears the RAM.
         * On error release the panel and retry cold on the next request. */
        uint32_t reset_at=rtos_get_time();
        rtos_delay_milliseconds(10);
        bool configured=ready(false,true) && panel_registers();
        BK_LOGI("ink","EPSW=%u,%u,%u,%u\r\n",(unsigned)start,reset_path,
            (unsigned)configured,(unsigned)(rtos_get_time()-reset_at));
        (void)reset_at;
        if(!configured)goto done;
    }else if(!powered && !startup())goto done;
    if(purge && !paper_purge(!board_level(PIN_USB_PRESENT_N)))goto done;
    if(rapid && !continuous){
        const uint8_t ctrl[]={0,0};
        if(!reg(0x3C,0x80) || !command(0x21,ctrl,sizeof ctrl))goto done;
    }
    if(rapid && (!custom || !hot || fast_play!=play || text_wave!=text ||
                 conditioned_wave!=conditioned || (play && loaded_gear!=gear))){
        unsigned units=want?ink_units(steps):ink_drive(play,text,gear);
        if(!load_motion(units,conditioned))goto done;
        conditioned_wave=conditioned;
        text_wave=text;
        custom=true;fast_play=play;loaded_gear=gear;
    }
    for(unsigned i=0;i<count;i++){
        const area_t *cursor=i?areas+i-1:NULL;
        area_t before=warm?prior_box(areas[i]):areas[i];
        if(before.w){
            if(!window(before,cursor) || !write_plane(0x26,full?pixels:shown,before))goto done;
            old_bytes+=before.w*before.h/8u;
            cursor=&before;
        }
        if(!window(areas[i],cursor) || !write_plane(0x24,pixels,areas[i]))goto done;
    }
    /* On a newly loaded differential waveform bound the RAM range
     * to actual changes, including page counters and running title.
     * Cached CF and cold plane seeding keep their whole-screen range. */
    bool prose_range=prose && warm && (!online_lut ||
        (uint32_t)(rtos_get_time()-factory_lut_at)>=45000u);
    area_t active=((sample || prose_range) && !full)?sample_range(changed):screen;
    bool restricted=active.w!=screen.w || active.h!=screen.h;
    if(!rapid){
        if(!stock_range(active,full))goto done;
    }else if(local && !window(active,NULL))goto done;
    if(trace_return){
        unsigned footer_hit=0,tag_hit=0;
        for(unsigned i=0;i<count;i++){
            const area_t u=areas[i];
            /* Logical xy rectangles for the keycap and IAQ badge.
             * A RAM window overlap does not itself imply a bit change. */
            if(u.x<55 && u.x+u.w>17 && u.y<456 && u.y+u.h>391)footer_hit++;
            if(u.x<655 && u.x+u.w>595 && u.y<223 && u.y+u.h>27)tag_hit++;
        }
        BK_LOGI("ink","EPBOX=%u,%u,%u,%u\r\n",count,footer_hit,tag_hit,bytes);
        (void)footer_hit;(void)tag_hit;
    }
    drive=rtos_get_time();begin=panel_us();
    /* Standard pages leave the analog supply off. In-game stop it on
     * idle, exit, fault, power change or the hard experiment limit. */
    bool keep=burst && rapid;
    /* The USB live view may retain digital RAM across 6 s samples.
     * Both factory sequences disable the analog rails and oscillator.
     * Re-read the panel temperature even if the user never leaves the
     * page. This only reloads the standard differential waveform. */
    bool fresh=!sample && !prose_range && online_lut && (uint32_t)(drive-factory_lut_at)<45000u;
    uint8_t mode=full?0xF7:!rapid?(fresh?0xCF:0xFF):keep?(hot?0x0C:0xCC):0xCF;
    ok=activate(mode,true);
    finish=panel_us();elapsed=rtos_get_time()-drive;
    if(!ok)goto done;
    if(mode==0xFF)factory_lut_at=drive;
    /* Same contract as OSPTEK's BW example. Once BUSY falls, synchronize
     * the two controller planes to the target before leaving the panel
     * idle. No second activation. Small USB sensor deltas only. A dense
     * transition still defers the old-plane repair to the next transfer.
     * If either write fails, abandon digital RAM. Glass was already driven
     * so preserve the host history and rehydrate both planes next time. */
    if(sample && local && usb && bytes<=MIRROR_BYTES && count<=MIRROR_LIMIT){
        bool sent_all=true;
        for(unsigned i=0;i<count && sent_all;i++){
            area_t a=areas[i];
            sent_all=window(a,NULL) && mirror(pixels,a);
        }
        mirrored=sent_all && position(screen);
        if(!mirrored)shutdown_panel(false);
        BK_LOGI("ink","EPMIR=%u,%u,%u,%u,%u,%u\r\n",(unsigned)drive,
             (unsigned)mirrored,bytes*2u,active.w,active.h,(unsigned)(rtos_get_time()-drive-elapsed));
    }else if(restricted && burst && !position(screen)){
        shutdown_panel(false);
    }
    if(moved || (placeable && !home.active))next.since=rtos_get_time();
    home=next;
    if(moved)BK_LOGI("ink","EPSHIFT=%u,%u,%d,%d\r\n",(unsigned)start,
        (unsigned)home.place,(int)home_dx[home.place],(int)home_dy[home.place]);
    if(track || full)
        ink_record(&dwell,rtos_get_time(),track && !aged?&fixed:NULL);
    if(aged)BK_LOGI("ink","EPHOLD=%u,%u,%u,%u\r\n",(unsigned)start,
        fixed.oldest,fixed.erased,fixed.flips);
    if(full)memset(&exposure,0,sizeof exposure);
    else if(sample && shown)ink_expose(&exposure,shown,pixels);
    /* Count only an experimental waveform which reached BUSY release,
     * never a duplicate frame or a safety fallback to a factory full. */
    full_completed=full;
    gray_glass=false;
    rapid_completed=rapid;
    phase_n=rapid?want:0u;
    phase_work=phase_n?work:(ink_work_t){0};
    continued_only=phase_n && !work.moved && work.continued;
    if(full)phase_unavailable=false;
    hot=keep;
    primed=powered;
    if(mirrored || !powered)memset(previous,0,sizeof previous);
    else memcpy(previous,changed,sizeof previous);
    online_lut=powered && !full;
    if(shown){
        if(sprites)memcpy(shown+376*60,pixels+376*60,173*60);
        else memcpy(shown,pixels,BADGE_FB_SIZE);
        unchecked=continuous;
        if(!unchecked)shown_crc=badge_crc32(pixels,BADGE_FB_SIZE);
        synced=true;
    }
    uint32_t painted=rtos_get_time();
    if(usb && (photo || reading) && !full && !rapid && !mirrored && primed && synced)
        repair=(repair_t){.at=painted,.due=painted+(prose?60u:210u),.armed=true,.prose=prose};
    if(full)prose_flips=prose_turns=0;
    else if(turn){
        if(prose_turns<PROSE_TURNS)prose_turns++;
        if(prose_flips<PROSE_BUDGET)prose_flips+=ink.flips;
    }
    if(prose)BK_LOGI("ink","EPREAD=%u,%u,%u,%u,%u,%u\r\n",
        ink.flips,prose_turns,prose_flips,old_bytes,bytes,(unsigned)full);
    if(photo_edge || photo)
        BK_LOGI("ink","EPART=%u,%u,%u,%u\r\n",glass_photo,photo,(unsigned)full,(unsigned)mode);
    glass_photo=photo;
    if(full){
        stock_flips=0;stock_large=false;stock_passes=0;
    }else if(!rapid && !play){
        if(stock_passes<STOCK_PASS_LIMIT)stock_passes++;
        if(ink.flips>=INK_DENSE)stock_large=true;
        if(stock_flips<INK_DOTS)stock_flips+=ink.flips;
    }
    if(sample)BK_LOGI("ink","EPWEAR=%u,%u,%u,%u,%u\r\n",(unsigned)painted,
        stock_passes,stock_flips,(unsigned)exposure.peak,(unsigned)mode);
    if(full){
        needs_clean=picture_outstanding=false;erased_total=0;
    }else if(rapid){
        needs_clean=true;
        /* Count only completed non-game activations. Failed or skipped
         * frames neither add pixels nor postpone the idle deadline. */
        if(!play){
            if(erased_total<INK_RETIRE)erased_total+=ink.erased;
            /* One large picture can leave a recognizable silhouette
             * long before the aggregate threshold. Wait until browsing
             * stops. A later sparse change must not forget the picture. */
            if(ink_picture(ink))picture_outstanding=true;
            retire_at=painted+(picture_outstanding?INK_PICTURE_MS:INK_SETTLE_MS);
        }
    }
    if(!play && (policy&EPD_RAPID)){
        unsigned duration=conditioned?20u:rapid?ink_drive(false,text,gear):0u;
        BK_LOGI("ink","INK=%u,%u,%u,%u,%u,%u\r\n",(unsigned)start,ink.erased,ink.flips,
                duration,(unsigned)erased_total,full);
        (void)duration;
    }
    /* SSD1677 p.43, digital sleep permits RAM access with clock and
     * DC/DC disabled. USB input changes close the session immediately.
     * Never postpone the analog cutoff just because a book is open. */
    awake_cache=burst && !usb && !play && (policy&(EPD_AWAKE_READ|EPD_AWAKE_CHAT));
    unsigned awake_ms=(policy&EPD_AWAKE_READ)?AWAKE_READ_MS:AWAKE_CHAT_MS;
    cache_until=painted+(reading?USB_READ_MS:usb?USB_CACHE_MS:awake_cache?awake_ms:IDLE_MS);
    /* A bounded USB browsing interval can span a second key press.
     * Sparse, text, reader, battery and game traffic retain 180 ms. */
    idle_at=hot?painted+((conditioned && usb)?BROWSE_IDLE_MS:PLAY_IDLE_MS):cache_until;
done:
    if(ok && full && !photo && request_base && !base_disabled && synced && shown){
        base_pending=true;
        base_release=!burst;
        base_usb=usb && passive;
    }
    if(!ok || (!burst && !base_pending))shutdown_panel(ok);
    if(ok){
        stock_finished=rtos_get_time();
        if(full)stock_full_at=stock_finished;
        stock_gap=full?6000u:4500u;
    }
    if(play && rapid && ok){
        ++completions;
        if(phase_n)BK_LOGI("ink","PXL=%u,%u,%u,%u,%u,%u\r\n",completions,gear,phase_n,
                          work.moved,work.continued,work.more);
        /* Count only completed BUSY assert/release cycles, not unchanged
         * frames, attempted paints, timer events or physics updates. */
        BK_LOGI("ink","MOT=%u,%u,%u,%u,%u,%u,%u\r\n",(unsigned)entry,gear,
           completions,bytes+old_bytes,(unsigned)(begin-entry),(unsigned)(finish-begin),(unsigned)finish);
        (void)entry;(void)begin;(void)finish;
        return true;
    }
    if(sample && ok && (projected || local)){
        BK_LOGI("ink","EPSEL=%u,%u,%u,%u,%u,%u\r\n",(unsigned)start,
            plan_bytes,bytes,plan_count,count,projected);
    }
    (void)plan_bytes;(void)plan_count;
    BK_LOGI("ink","EPSTAT=%u,%u,%u,%u,%u,%u\r\n",(unsigned)start,
        (unsigned)PANEL_SPI_HZ,(unsigned)(begin?begin-entry:0u),
        (unsigned)(finish?panel_us()-finish:0u),(unsigned)short_lows,(unsigned)busy_rejects);
    BK_LOGI("ink","paint %s windows=%u bytes=%u drive=%u total=%u ok=%u\r\n",
       full?"full":local?"local":"fast",count,bytes,elapsed,(unsigned)(rtos_get_time()-start),ok);
    BK_LOGI("ink","EPX=%u,%u,%u,%u,%u,%u,%u,%u\r\n",(unsigned)start,policy,warm,full,
       rapid,bytes+old_bytes+(mirrored?2u*bytes:0u),(unsigned)elapsed,(unsigned)(rtos_get_time()-start));
    (void)warm;(void)elapsed;
    return ok;
}
#else
bool epd_gray_available(void){return false;}
bool epd_present_gray_poll(const uint8_t *high,const uint8_t *low,bool force,epd_idle_fn poll)
{(void)high;(void)low;(void)force;(void)poll;return false;}
bool epd_present_gc16_poll(const uint8_t *high,const uint8_t *low,struct ink_gc16 *extra,bool with_baseline,epd_idle_fn poll)
{(void)high;(void)low;(void)extra;(void)with_baseline;(void)poll;return false;}
uint32_t epd_air_wait(uint32_t now){(void)now;return 0;}
uint32_t epd_base_wait(uint32_t now){(void)now;return UINT32_MAX;}
bool epd_base_poll(uint32_t now,bool allow,epd_idle_fn poll)
{(void)now;(void)allow;(void)poll;return false;}
bool epd_air_care(uint32_t now){(void)now;return false;}
bool epd_last_full(void){return false;}
bool epd_last_rapid(void){return false;}
bool epd_motion_pending(void){return false;}
bool epd_last_continuation(void){return false;}
uint32_t epd_clean_wait(uint32_t now){(void)now;return UINT32_MAX;}
uint32_t epd_idle_sync(uint32_t now){(void)now;return UINT32_MAX;}
uint32_t epd_service(uint32_t now,bool stop){(void)now;(void)stop;return UINT32_MAX;}
uint32_t epd_before_wait(uint32_t now,bool allow){(void)now;(void)allow;return UINT32_MAX;}
bool epd_present(const uint8_t *pixels,unsigned policy){(void)pixels;(void)policy;return false;}
#endif
/* The display and the orientation service have the same sole owner.
 * No ISR or second thread touches the rendering model. The callback is
 * never installed for a short-pulse experiment. Clear it on all exits. */
bool epd_present_poll(uint8_t *pixels,unsigned policy,epd_idle_fn poll)
{
#if BADGE_EPD_ENABLE
    wait_hook=(policy&EPD_RAPID)?NULL:poll;
    home_canvas=(policy&EPD_SENSOR)?pixels:NULL;
    bool ok=epd_present(pixels,policy);
    home_canvas=NULL;
    wait_hook=NULL;
    return ok;
#else
    (void)poll;
    return epd_present(pixels,policy);
#endif
}
bool epd_update(const uint8_t *pixels){return epd_present(pixels,0);}
