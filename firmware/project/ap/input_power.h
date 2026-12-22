#pragma once
#include "terminal.h"
bool controls_start(void);
typedef enum { KEY_NONE, KEY_PREV, KEY_NEXT, KEY_OK, KEY_BACK, KEY_HOME, KEY_AUTO, KEY_SOUND, KEY_HOP } button_t;
button_t controls_read(void);
void controls_flush(void);
void controls_notify(void);
void controls_play(bool active);
void wait_for_event(uint32_t timeout);
