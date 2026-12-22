#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
bool wake_model_open(void);
int wake_model_feed(int16_t *frame);
void wake_model_close(void);
int local_words(const int16_t *pcm, size_t samples, char *out, size_t cap, bool (*stop)(void));
