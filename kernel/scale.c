//
// scale.c
//
#include "scale.h"
#include "kccore.h"

#define BASE_HEIGHT	576		// KC picture 512 lines and a border

void ScaleLayout (unsigned nSignalWidth, unsigned nSignalHeight, unsigned nPanelWidth,
		  unsigned nPanelHeight, unsigned nShape, TScreenLayout *p)
{
	static const uint8_t Shape[ShapeCount][2] = { {0,0}, {5,4}, {4,3}, {16,10}, {16,9}, {0,0} };
	if (nSignalWidth == 0 || nSignalHeight == 0) { nSignalWidth = 16; nSignalHeight = 9; }
	unsigned pw = nPanelWidth, ph = nPanelHeight;
	if (nShape != ShapeAuto && nShape < ShapeCount) { pw = Shape[nShape][0]; ph = Shape[nShape][1]; }
	// 576p/480p: no square pixels, wide TVs show them as 4:3 by themselves
	else if (pw && ph && nSignalWidth == 720 && pw * 10 > ph * 15) { pw = 4; ph = 3; }

	p->nHeight = BASE_HEIGHT;
	p->nWidth = (BASE_HEIGHT * nSignalWidth / nSignalHeight + 8) & ~15u;
	if (p->nWidth < 672)			// portrait or odd: keep the KC picture whole
	{
		p->nWidth = 672;
		p->nHeight = (672 * nSignalHeight / nSignalWidth + 1) & ~1u;
		if (p->nHeight < BASE_HEIGHT) p->nHeight = BASE_HEIGHT;
	}
	p->nPicWidth = 2 * KC_WIDTH;
	p->nRepeat = 2;
	if (pw == 0 || ph == 0) return;

	// in 1/1000: how much wider the signal is than the panel
	unsigned f = (unsigned) ((uint64_t) nSignalWidth * ph * 1000 / ((uint64_t) nSignalHeight * pw));
	if (f > 970 && f < 1030) return;
	if (f < 1000)				// narrower: from twice the size, so nothing gets lost
	{
		if (f < 500) f = 500;
		p->nWidth *= 2;
		p->nHeight *= 2;
		p->nRepeat = 4;
	}
	p->nPicWidth = (KC_WIDTH * p->nRepeat * f / 1000 + 4) & ~7u;
	if (p->nPicWidth > p->nWidth) p->nPicWidth = p->nWidth;
	if (p->nPicWidth > SCALE_MAX_WIDTH) p->nPicWidth = SCALE_MAX_WIDTH;
}

// Every output pixel covers source/width of a source pixel: inside one pixel
// it keeps its colour, across an edge it gets the mix. Sharp, but even.
void ScaleMap (TScaleMap *pMap, unsigned nSourceWidth, unsigned nWidth)
{
	pMap->nWidth = nWidth;
	for (unsigned x = 0; x < nWidth; x++)
	{
		uint32_t a = x * nSourceWidth, b = a + nSourceWidth;	// in 1/nWidth source pixels
		uint32_t s = a / nWidth, e = (b - 1) / nWidth;
		uint32_t m = 0;
		if (e > s)
		{
			m = (b - (s + 1) * nWidth) * 256 / nSourceWidth;
			if (m > 255) m = 255;
		}
		pMap->Left[x] = (uint16_t) s;
		pMap->Mix[x] = (uint8_t) m;
	}
}

void ScaleLine (const TScaleMap *pMap, uint32_t *pDest, const uint8_t *pSource, const uint32_t *pPalette)
{
	for (unsigned x = 0; x < pMap->nWidth; x++)
	{
		const uint8_t *s = pSource + pMap->Left[x];
		uint32_t c = pPalette[s[0] & 127], m = pMap->Mix[x];
		if (m)
		{
			uint32_t d = pPalette[s[1] & 127], n = 256 - m;
			c = 0xFF000000
			  | (((c & 0xFF00FF) * n + (d & 0xFF00FF) * m) >> 8 & 0xFF00FF)
			  | (((c & 0x00FF00) * n + (d & 0x00FF00) * m) >> 8 & 0x00FF00);
		}
		pDest[x] = c;
	}
}
