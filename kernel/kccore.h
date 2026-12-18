//
// kccore.h -- the KC85/4 itself (chips kc85.h) behind a small interface.
// Platform independent: the same file runs on the Pi and in tests/ on a PC.
//
#ifndef _kccore_h
#define _kccore_h

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KC_WIDTH	320
#define KC_HEIGHT	256
#define KC_FB_PITCH	512		// bytes per line of KcPicture()

enum { KcRomCaosC, KcRomCaosE, KcRomBasic, KcRomM012, KcRomM026, KcRomM027, KcRomCount };
enum { KcModNone, KcModM022, KcModM011, KcModM026, KcModM027, KcModM012, KcModCount };
enum { KcLoadOK, KcLoadUnknown, KcLoadBadAddress };

typedef void TKcAudio (const float *pSamples, int nSamples);

// the ROM images must stay in memory; CAOS and BASIC are required
typedef struct
{
	const char *pName;		// file name in the folder rom
	unsigned nSize;
	uint32_t nCRC;			// the file is also known by its contents
	bool bNeeded;
}
TKcRomInfo;
const TKcRomInfo *KcRomInfo (unsigned nRom);
int KcFindRom (const void *pData, size_t nSize);	// KcRom... by contents, -1 = unknown

void KcSetRom (unsigned nRom, const void *pData, size_t nSize);
bool KcInit (unsigned nSampleRate, TKcAudio *pAudio);
void KcSetSampleRate (unsigned nSampleRate);	// also while it runs
void KcReset (void);			// power off and on
// A line of the KC85/4 has 113 ticks, one of the KC85/3 112. Programs that use
// the blink circuit within the picture (Digger) look very different with them.
void KcSetLine85_3 (bool bOn);		// takes effect with the next frame
unsigned KcFrameUs (void);		// 1/1000000 s per frame
void KcRunFrame (void);			// up to the end of the visible picture

const uint8_t *KcPicture (void);	// palette index per pixel
const uint32_t *KcPalette (void);	// 36 entries, 0xAABBGGRR

void KcKey (uint8_t nCode, bool bDown);

// .KCC / .TAP; the buffer must have 4 KB of zeros after nSize
int KcLoad (const void *pData, size_t nSize, bool bStart, bool *pbStarted);

// slot 0 = module shaft 08, 1 = 0C. Takes effect with the next KcReset().
bool KcModuleAvailable (unsigned nModule);
const char *KcModuleName (unsigned nModule);
void KcSetModule (unsigned nSlot, unsigned nModule);

uint8_t KcPeek (uint16_t nAddr);	// for tests

#ifdef __cplusplus
}
#endif

#endif
