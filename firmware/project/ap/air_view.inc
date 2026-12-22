/* Only this UI layer is allowed to hold values during heater changes.
 * A real, qualified climate pair can be newer than the last gas result. */
enum { AIR_SNAPSHOT_MS=210000u, GAS_SNAPSHOT_MS=600000u };
static inline bool app_full_held(const model_t *m)
{
    return m->hold_air && m->previous_air.env.valid &&
        (uint32_t)(m->now-m->previous_air.published)<=AIR_SNAPSHOT_MS;
}
static inline bool app_gas_held(const model_t *m)
{
    return m->hold_gas && m->previous_air.env.valid &&
        m->previous_air.env.gas==GAS_VALID && iaq_ready(&m->previous_air.q) &&
        (uint32_t)(m->now-m->previous_air.published)<=GAS_SNAPSHOT_MS;
}
static inline const env_report_t *app_display_gas(const model_t *m)
{
    if(app_full_held(m) || app_gas_held(m))return &m->previous_air;
    return m->hold_air?NULL:&m->air;
}
static inline void app_air_capture(model_t *m)
{
    env_report_t e;
    if(monitor_get(&e) && !e.recovering && e.env.valid && e.env.gas==GAS_VALID){
        if(!m->hold_gas || iaq_ready(&e.q))m->previous_air=e;
        m->hold_gas=iaq_ready(&m->previous_air.q);
    }
    m->hold_air=true;
}
static inline bool app_air_accept(model_t *m,const env_report_t *e)
{
    if(e->recovering && e->climate!=CLIMATE_OK){m->hold_air=true;return false;}
    m->air=*e;
    m->hold_air=false;
    if(!e->recovering && e->env.valid && e->env.gas==GAS_VALID){
        if(iaq_ready(&e->q))m->hold_gas=false;
        if(!m->hold_gas)m->previous_air=*e;
    }
    return true;
}
static inline unsigned app_air_bucket(model_t *m)
{
    if(!(m->hold_air || m->hold_gas) || !m->previous_air.env.valid)return 0;
    uint32_t age=m->now-m->previous_air.published;
    if(age>GAS_SNAPSHOT_MS){
        m->previous_air=(env_report_t){0};m->hold_gas=false;return 0;
    }
    if(app_full_held(m))return 1u+age/60000u;
    return app_gas_held(m)?8u+age/60000u:0;
}
