//
// keymap.h -- German PC keyboard (USB HID usage codes) -> KC85/4 key codes
//
#ifndef _keymap_h
#define _keymap_h

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 0 = no key of the KC
uint8_t KeymapToKC (uint8_t nUsage, bool bShift, bool bAltGr);

#ifdef __cplusplus
}
#endif

#endif
