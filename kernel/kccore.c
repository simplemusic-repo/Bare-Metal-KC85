//
// kccore.c -- chooses the model and keeps what both share: ROMs, modules
//
#include "kccore.h"
#include "kcmodel.h"

#define M3	(1 << KcModel3)
#define M4	(1 << KcModel4)

static const TKcRomInfo s_RomInfo[KcRomCount] =
{
	{ "caos42_c000.bin", 0x1000, 0x57D9AB02, M4 },
	{ "caos42_e000.bin", 0x2000, 0xEE273933, M4 },
	{ "basic_c000.bin",  0x2000, 0xDFE34B08, M3 | M4 },
	{ "caos31_e000.bin", 0x2000, 0x639E4864, M3 },
	{ "m012.bin",	     0x2000, 0x02263B40, 0 },
	{ "m026.bin",	     0x2000, 0x501DFA5F, 0 },
	{ "m027.bin",	     0x2000, 0x16A61A21, 0 },
};

static const struct { const char *pName; int nRom; } s_Modules[KcModCount] =
{
	{ "leer", -1 },
	{ "M022  16 KB RAM", -1 },
	{ "M011  64 KB RAM", -1 },
	{ "M026  FORTH", KcRomM026 },
	{ "M027  Entwicklung (EDAS)", KcRomM027 },
	{ "M012  TEXOR", KcRomM012 },
};

static TKcSetup s_Setup;
static unsigned s_nModel = KcModel4, s_nNextModel = KcModel4;
static const TKcModel *s_p = &KcModel85_4;
static bool s_bLine85_3;

const TKcRomInfo *KcRomInfo (unsigned nRom)
{
	return nRom < KcRomCount ? &s_RomInfo[nRom] : 0;
}

int KcFindRom (const void *pData, size_t nSize)
{
	uint32_t c = 0xFFFFFFFF;
	for (size_t i = 0; i < nSize; i++)
	{
		c ^= ((const uint8_t *) pData)[i];
		for (int b = 0; b < 8; b++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0);
	}
	for (int r = 0; r < KcRomCount; r++)
		if (s_RomInfo[r].nSize == nSize && s_RomInfo[r].nCRC == ~c) return r;
	return -1;
}

void KcSetRom (unsigned nRom, const void *pData, size_t nSize)
{
	if (nRom >= KcRomCount || nSize != s_RomInfo[nRom].nSize) return;
	s_Setup.pRom[nRom] = pData;
	s_Setup.nRomSize[nRom] = (unsigned) nSize;
}

bool KcModelAvailable (unsigned nModel)
{
	if (nModel >= KcModelCount) return false;
	for (unsigned r = 0; r < KcRomCount; r++)
		if ((s_RomInfo[r].nModels >> nModel & 1) && !s_Setup.pRom[r]) return false;
	return true;
}

void KcSetModel (unsigned nModel)	{ if (nModel < KcModelCount) s_nNextModel = nModel; }
unsigned KcModel (void)			{ return s_nModel; }

void KcReset (void)
{
	if (KcModelAvailable (s_nNextModel)) s_nModel = s_nNextModel;
	s_p = s_nModel == KcModel3 ? &KcModel85_3 : &KcModel85_4;
	s_p->pPowerOn (&s_Setup);
}

bool KcInit (unsigned nSampleRate, TKcAudio *pAudio)
{
	s_Setup.nSampleRate = nSampleRate;
	s_Setup.pAudio = pAudio;
	if (!KcModelAvailable (s_nNextModel)) return false;
	KcReset ();
	return true;
}

void KcSetSampleRate (unsigned nSampleRate)
{
	s_Setup.nSampleRate = nSampleRate;
	s_p->pSetSampleRate (nSampleRate);
}

void KcSetLine85_3 (bool bOn)	{ s_bLine85_3 = bOn; }
unsigned KcFrameUs (void)	{ return s_p->pFrameUs (s_bLine85_3); }
void KcRunFrame (void)		{ s_p->pRunFrame (s_bLine85_3); }
const uint8_t *KcPicture (void)	{ return s_p->pPicture (); }
const uint32_t *KcPalette (void) { return s_p->pPalette (); }
uint8_t KcPeek (uint16_t nAddr)	{ return s_p->pPeek (nAddr); }

void KcKey (uint8_t nCode, bool bDown)
{
	if (nCode) s_p->pKey (nCode, bDown);
}

bool KcIsFor85_4 (const void *pData, size_t nSize)
{
	// OUT (84h),A and OUT (86h),A; one or two may be data by chance
	const uint8_t *p = (const uint8_t *) pData;
	unsigned n = 0;
	for (size_t i = 128; i + 1 < nSize; i++)
		if (p[i] == 0xD3 && (p[i + 1] == 0x84 || p[i + 1] == 0x86)) n++;
	return n >= 3;
}

int KcLoad (const void *pData, size_t nSize, bool bStart, bool *pbStarted)
{
	return s_p->pLoad (pData, nSize, bStart, pbStarted);
}

bool KcModuleAvailable (unsigned nModule)
{
	return nModule < KcModCount && (s_Modules[nModule].nRom < 0 || s_Setup.pRom[s_Modules[nModule].nRom]);
}

const char *KcModuleName (unsigned nModule)
{
	return nModule < KcModCount ? s_Modules[nModule].pName : "?";
}

void KcSetModule (unsigned nSlot, unsigned nModule)
{
	if (nSlot < 2 && nModule < KcModCount) s_Setup.nModule[nSlot] = nModule;
}
