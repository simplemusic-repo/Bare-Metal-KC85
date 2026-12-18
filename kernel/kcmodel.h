//
// kcmodel.h -- one compiled model (KC85/3 or KC85/4), see kcmodel.inc
//
#ifndef _kcmodel_h
#define _kcmodel_h

#include "kccore.h"

typedef struct
{
	const void *pRom[KcRomCount];		// checked by kccore.c
	unsigned nRomSize[KcRomCount];
	unsigned nModule[2];
	unsigned nSampleRate;
	TKcAudio *pAudio;
}
TKcSetup;

typedef struct
{
	void (*pPowerOn) (const TKcSetup *pSetup);
	void (*pRunFrame) (bool bLine85_3);
	unsigned (*pFrameUs) (bool bLine85_3);
	const uint8_t *(*pPicture) (void);
	const uint32_t *(*pPalette) (void);
	void (*pKey) (uint8_t nCode, bool bDown);
	int (*pLoad) (const void *pData, size_t nSize, bool bStart, bool *pbStarted);
	void (*pSetSampleRate) (unsigned nSampleRate);
	uint8_t (*pPeek) (uint16_t nAddr);
}
TKcModel;

extern const TKcModel KcModel85_3, KcModel85_4;

#endif
