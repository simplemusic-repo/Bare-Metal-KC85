//
// hdmimode.h -- resolutions and 50/60 Hz. The firmware reads the choice from
// hdmi.txt on the boot partition (included by config.txt). A new choice is
// tried first: without a confirmation the Pi goes back to the one before.
// Platform independent, tested on a PC (tests/).
//
#ifndef _hdmimode_h
#define _hdmimode_h

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HDMI_AUTO	0		// resolution 0: the monitor decides, also the rate

enum { HdmiOK, HdmiNew, HdmiTrying };	// trying: was started once, not confirmed

typedef struct
{
	unsigned nResolution, n60Hz;		// n60Hz: 0 = 50 Hz, 1 = 60 Hz
	unsigned nOldResolution, nOld60Hz;	// to go back to
	unsigned nStatus;
}
THdmiMode;

unsigned HdmiCount (void);
const char *HdmiName (unsigned nResolution);

// 400 bytes are enough; returns the length
unsigned HdmiBuild (const THdmiMode *pMode, char *pText);
// anything unreadable gives automatic, OK
void HdmiParse (const char *pText, THdmiMode *pMode);

#ifdef __cplusplus
}
#endif

#endif
