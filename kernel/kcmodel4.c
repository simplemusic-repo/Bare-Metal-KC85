//
// kcmodel4.c -- KC85/4
//
// Measured on a KC85/4 (robotrontechnik.de forum, thread 14613): 1.7734475 MHz,
// but one clock in every line is stretched to 1/1.28978 us. That makes 113
// clocks per line (15.64 kHz) and 1.7675816 MHz on average.
//
#define CHIPS_KC85_TYPE_4
#define KC85_FREQUENCY		1767582
#define KC85_SCANLINE_TICKS	s_nLineTicks
static unsigned s_nLineTicks = 113;
#define KC_MODEL	KcModel85_4
#include "kcmodel.inc"
