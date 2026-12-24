/* Optional output for replay_energy.py. Only compiled in the test binary.
 * Emit only the bytes changed at each timestamp. All rows represent
 * real UI output, including the duplicate frames the panel can skip. */
static bool drifting;
static unsigned desk_triangle(unsigned t,unsigned peak)
{
    t%=2u*peak;
    return t<peak?t:2u*peak-t;
}
static void desk_variation(unsigned i)
{
    /* Add a slow temperature, humidity and pressure drift, sub-display
     * jitter, and a changing gas resistance to the same six humidity events.
     * A single serial number always has the same inputs in both passes. */
    if(i<360u)return;
    i-=360u;
    unsigned k=(i*1664525u+1013904223u)^(i*2153u);
    mock_report.env.temp_centi+=desk_triangle(i/7,338);
    mock_report.env.rh_centi+=desk_triangle(i/10,146)+((k>>12)%8u);
    mock_report.env.pressure_pa=101325u+desk_triangle(i/8,350);
    mock_report.env.gas_ohm=48000u+desk_triangle(i*3,6000)+((k>>7)%137u);
    mock_report.q.iaq10=615u+desk_triangle(i/6,165)+((k>>9)%7u);
    mock_report.index10=mock_report.q.iaq10;
    assert(mock_report.env.pressure_pa<=101675u && mock_report.q.iaq10<800u);
}
static void day_frame(unsigned ms)
{
    static uint8_t current[BADGE_FB_SIZE],previous[BADGE_FB_SIZE];
    static const char digits[]="0123456789abcdef";
    app.now=ticks;
    ui_render(current,&app);
    /* A line of byte changes avoids a large file or platform-specific
     * binary pipe. Validate the reconstructed frame on the driver side. */
    printf("%u %u ",ms,badge_crc32(current,sizeof current));
    for(unsigned p=0;p<sizeof current;p++)if(current[p]!=previous[p]){
        for(int shift=12;shift>=0;shift-=4)putchar(digits[(p>>shift)&15u]);
        putchar(digits[current[p]>>4]);putchar(digits[current[p]&15u]);
        previous[p]=current[p];
    }
    putchar('\n');
}

#include "air_stable.h"
/* Validated numeric values from a continuous local AQ2/AQE segment.
 * Replay the same rows at the nominal 3 s cadence, with no radio or card.
 * No timestamps, paths or identifiers go to the display process. */
static unsigned supplied_day(bool adaptive)
{
    reset();mock_monitor=true;app.page=ENV_PAGE;app.status=0;app.mv=4100;
    unsigned start=ticks,schedule=start,count=0,n=0,logs=0,pace[5]={0};
    air_logs=0;
    energy_policy_t p={.used_at=ticks};
    air_filter_t smooth={0};
    unsigned mismatches=0,longest=0,consecutive=0,changes=0,prior=0;
    int t;
    unsigned rh,pa,ohm,iaq,acc,tvoc,vacc,ppm,eacc;
    while(scanf("%d%u%u%u%u%u%u%u%u%u",&t,&rh,&pa,&ohm,&iaq,&acc,&tvoc,&vacc,&ppm,&eacc)==10){
        assert(n<28800u);
        unsigned ms=n*3000u;
        ticks=start+ms;app.now=ticks;
        (void)energy_wifi(&p,ticks,ENERGY_ECO,false,false,false);
        air_energy(ticks,adaptive && p.quiet,false);
        mock_report=(env_report_t){
            .serial=n+1,.published=ticks-65u,.climate=CLIMATE_OK,
            .env={true,GAS_VALID,t,rh,pa,ohm},
            .q={.valid=true,.stabilized=true,.run_in=true,.enabled=true,.accuracy=acc,
                .iaq10=iaq,.tvoc=true,.tvoc_ppb=tvoc,.tvoc_accuracy=vacc,
                .eco2=true,.eco2_ppm=ppm,.eco2_accuracy=eacc,.time=ms+20000u,
                .temp_ok=true,.hum_ok=true,.temp_centi=t,.hum_centi=rh}};
        assert(iaq_ready(&mock_report.q) && tvoc_ready(&mock_report.q) && eco2_ready(&mock_report.q));
        air_filter(&smooth,&mock_report);
        if(advance_lp(ticks,&schedule)){count++;day_frame(ms);}
        /* Compare the selected page with the newest filtered grade, before
         * BUSY delay. Distinct samples count for 3 s each. A brief grade
         * excursion entirely between probes can be intentionally skipped. */
        unsigned grade=air_grade((display_iaq(&mock_report)+5u)/10u);
        if(n && grade!=prior)changes++;
        prior=grade;
        if(grade!=air_grade((display_iaq(&app.air)+5u)/10u)){
            mismatches++;
            if(++consecutive>longest)longest=consecutive;
        }else consecutive=0;
        assert(app.energy_rate<5u);
        pace[app.energy_rate]++;
        assert(lines==(unsigned)(n%100u==0));logs+=lines;lines=0;
        n++;
    }
    assert(feof(stdin) && n>0 && logs==(n+99u)/100u && logs==air_logs && !measures);
    fprintf(stderr,"local inputs=%u log=%u regular=%u eco=%u stable=%u tracking=%u reserve=%u\n",
            n,logs,pace[0],pace[1],pace[2],pace[3],pace[4]);
    fprintf(stderr,"grade_changes=%u mismatch_samples=%u longest_mismatch_s=%u\n",
            changes,mismatches,longest*3u);
    return count;
}
