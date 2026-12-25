#pragma once
#include "ui.h"

/* Foreground only. The worker owns a private copy until it reports completion. */
void home_push_load(model_t *m);
bool home_push_clear(model_t *m);
bool home_push_enable(model_t *m,bool enabled);
unsigned home_push_control(model_t *m,const uint8_t *q,uint8_t *answer);
bool home_push_tick(model_t *m,bool allowed,bool online,bool *redraw);
uint32_t home_push_wait(uint32_t now,bool usb);
