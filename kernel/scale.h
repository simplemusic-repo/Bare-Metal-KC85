//
// scale.h -- picture shape: many monitors stretch a 16:9 signal over a 5:4
// panel (or the other way round). The picture is drawn wider or narrower so
// that it has the right shape on the glass. Platform independent (tests/).
//
#ifndef _scale_h
#define _scale_h

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { ShapeAuto, Shape5_4, Shape4_3, Shape16_10, Shape16_9, ShapeSignal, ShapeCount };

#define SCALE_MAX_WIDTH	2560

typedef struct
{
	unsigned nWidth, nHeight;	// of the framebuffer, same shape as the signal
	unsigned nPicWidth;		// the KC picture in it ...
	unsigned nRepeat;		// ... every KC line so many times (2 or 4)
}
TScreenLayout;

// signal in pixels, panel in any unit (0: not known); nShape overrides the panel
void ScaleLayout (unsigned nSignalWidth, unsigned nSignalHeight, unsigned nPanelWidth,
		  unsigned nPanelHeight, unsigned nShape, TScreenLayout *pLayout);

typedef struct
{
	unsigned nWidth;
	uint16_t Left[SCALE_MAX_WIDTH];		// source pixel
	uint8_t Mix[SCALE_MAX_WIDTH];		// share of the pixel to the right, 0..255
}
TScaleMap;

void ScaleMap (TScaleMap *pMap, unsigned nSourceWidth, unsigned nWidth);
void ScaleLine (const TScaleMap *pMap, uint32_t *pDest, const uint8_t *pSource, const uint32_t *pPalette);

#ifdef __cplusplus
}
#endif

#endif
