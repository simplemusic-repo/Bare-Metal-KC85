#pragma once
// beeper.h -- square-wave output of the KC85 tone generators.
//
// Same interface as chips/beeper.h (Andre Weissflog, zlib licence), rewritten
// for the Pi: the original runs a 128-step float filter on every CPU tick. Here
// a tick only counts how long the output was high; averaging and removing the
// DC part happen once per sound sample. This also keeps high tones clean.
#include <stdint.h>
#include <stdbool.h>

#define BEEPER_FIXEDPOINT_SCALE (256)	// fine steps: the rate follows the monitor

typedef struct {
    int tick_hz;
    int sound_hz;
    float base_volume;
} beeper_desc_t;

typedef struct {
    int state;
    int period;
    int counter;
    int ticks;
    int high;
    float base_volume;
    float volume;
    float sample;
    float dc;
} beeper_t;

static inline void beeper_init(beeper_t* b, const beeper_desc_t* desc) {
    *b = (beeper_t){
        .period = (desc->tick_hz * BEEPER_FIXEDPOINT_SCALE) / desc->sound_hz,
        .base_volume = desc->base_volume,
        .volume = 1.0f,
    };
    b->counter = b->period;
}

static inline void beeper_reset(beeper_t* b) {
    b->state = b->ticks = b->high = 0;
    b->counter = b->period;
    b->sample = b->dc = 0.0f;
}

static inline void beeper_set(beeper_t* b, bool state) { b->state = state ? 1 : 0; }
static inline void beeper_set_volume(beeper_t* b, float vol) { b->volume = vol; }

static inline bool beeper_tick(beeper_t* b) {
    b->ticks++;
    b->high += b->state;
    b->counter -= BEEPER_FIXEDPOINT_SCALE;
    if (b->counter > 0) {
        return false;
    }
    b->counter += b->period;
    const float s = ((float)b->high / (float)b->ticks) * b->volume * b->base_volume;
    b->ticks = b->high = 0;
    b->dc += (s - b->dc) * 0.004f;      // high-pass, about 30 Hz
    b->sample = s - b->dc;
    return true;
}
