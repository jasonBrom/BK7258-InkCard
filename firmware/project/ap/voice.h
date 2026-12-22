#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    VOICE_IDLE, VOICE_LISTENING, VOICE_THINKING, VOICE_PLAYING,
    VOICE_OFFLINE, VOICE_ERROR, VOICE_DONE, VOICE_STARTING, VOICE_QUIET, VOICE_MISS, VOICE_BIND, VOICE_READY, VOICE_TEXT, VOICE_FOLLOW
};

#include "reply_text.h"
#include "voice_panel.h"
unsigned voice_pages(void);
unsigned voice_heard_rows(void);
void voice_heard_line(unsigned index,char *out,size_t size);
bool voice_text_line(unsigned index,char *out,size_t size);
void voice_init(void);
void voice_wake_allow(bool yes);
bool voice_configure(const char *ipv4, uint16_t port, const char *key_hex);
void voice_toggle(void);
bool voice_speaker_enabled(void);
void voice_toggle_speaker(void);
bool voice_focus_requested(void);
void voice_local(bool computer);
void voice_stop(void);
int voice_state(void);
void voice_answer(char *dst, size_t size);

void music_init(void);
void ink_update_poll(bool idle);
void music_allow(bool allowed);
void music_stop(void);
unsigned music_view(char *text,size_t cap,char *ip);
