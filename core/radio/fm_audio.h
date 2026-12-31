// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The FM receiver's audio for the MDC-1200 decoder (docs/spec/mdc1200.md 6): on a channel whose MDC receive is on, the
// board's FM receive audio (the same path the APRS demodulator uses, hal_afsk.h rx_*) is started by the radio task and
// drained here, and every block goes to the decoder. APRS and this never run together: the radio core holds APRS off
// while this is active (aprs_ax25_rx_service wants none of a path it doesn't hold), and this waits while APRS's
// demodulator has the path (aprs_rx_listening).
#ifndef CORE_RADIO_FM_AUDIO_H
#define CORE_RADIO_FM_AUDIO_H

#include <stdint.h>
#include <stdbool.h>
#include "config.h"
#include "mdc/mdc1200.h"

#if CONFIG_MDC
// The channel wants the FM audio (it is FM, with MDC receive in force). Takes effect on the next service, which starts
// or stops the board's path
void fm_audio_want(bool on);
bool fm_audio_active(void);
// The radio task, every poll: start or stop the path, drain what it has and feed the decoder
void fm_audio_service(uint32_t now_ms);
// A burst the decoder has just read: true once, and it is cleared
bool fm_audio_take_mdc(mdc_frame_t *f);
// Counters for the debug link: blocks read, starts the board refused
void fm_audio_stats(uint32_t *blocks, uint32_t *refusals);
#else
// No MDC in this build: nothing to decode, and the path stays the APRS demodulator's
static inline void fm_audio_want(bool on) { (void)on; }
static inline bool fm_audio_active(void) { return false; }
static inline void fm_audio_service(uint32_t now_ms) { (void)now_ms; }
static inline bool fm_audio_take_mdc(mdc_frame_t *f) { (void)f; return false; }
static inline void fm_audio_stats(uint32_t *blocks, uint32_t *refusals) { *blocks = 0; *refusals = 0; }
#endif

#endif
