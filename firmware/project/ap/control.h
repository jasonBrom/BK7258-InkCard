#pragma once
#include "ui.h"
/* All cross-task requests are copied. A pointer to the caller's stack is
 * never retained. The UI thread remains the only TF/EPD owner. */
enum { CONTROL_FRAMESIZE=192, CONTROL_PEERS=4, CONTROL_LEGACY=4,
       C_OK=0, C_BUSY=1, C_INPUT=2, C_TF=3, C_MISSING=4, C_FORMAT=5, C_IO=6,
       C_CHANGED=7, C_POWER=8, C_CONSENT=9, C_MEMORY=10, C_RANGE=11,
       C_TIMEOUT=12, C_NO_SLOTS=13, C_UNSUPPORTED=14, C_OCCUPIED=15 };
enum { CONTROL_WINDOW=256*1024 };
unsigned control_push(const uint8_t *q,unsigned peer,const uint8_t *src,unsigned bytes);
bool control_spool(char tmp[20],unsigned pos,const uint8_t *data,unsigned bytes,uint32_t epoch);
bool control_spool_finish(const char *tmp,const char *name,unsigned n,uint32_t epoch);
void control_spool_drop(const char *tmp,uint32_t epoch);
void control_init(void);
void control_request(uint8_t data[192],unsigned peer,bool wired);
bool control_tick(model_t *m,bool idle,bool *redraw);
bool control_legacy_allowed(void);
bool panel_store(model_t *m);
bool control_peer(unsigned index,uint8_t public_key[65]);
bool control_pairing(void);
void control_register(uint8_t data[192],const uint8_t public_key[65],uint32_t code);
bool control_pending(void);
/* Foreground only. Includes gaps between file-transfer packets. */
bool control_media_idle(void);
bool control_card_write(const char *name,const uint8_t *bytes,unsigned count,uint32_t epoch);
