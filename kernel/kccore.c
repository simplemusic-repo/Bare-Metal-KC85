//
// kccore.c
//
#include "kccore.h"
#include <string.h>

#ifndef NDEBUG
#define NDEBUG		// kc85.h has one plain assert()
#endif
#include <assert.h>

#define CHIPS_IMPL
#define CHIPS_KC85_TYPE_4
#define CHIPS_ASSERT(c) ((void) 0)
// Measured on a KC85/4 (robotrontechnik.de forum, thread 14613): 1.7734475 MHz,
// but one clock in every line is stretched to 1/1.28978 us. That makes 113
// clocks per line (15.64 kHz) and 1.7675816 MHz on average.
#define KC85_FREQUENCY		1767582
#define KC85_SCANLINE_TICKS	s_nLineTicks
static unsigned s_nLineTicks = 113;

#include "chips/chips_common.h"
#include "chips/z80.h"
#include "chips/z80ctc.h"
#include "chips/z80pio.h"
#include "beeper.h"
#include "chips/kbd.h"
#include "chips/mem.h"
#include "chips/clk.h"
#include "systems/kc85.h"

static kc85_t s_KC;
static chips_range_t s_Rom[KcRomCount];
static bool s_bLine85_3;
static unsigned s_nModule[2];
static unsigned s_nSampleRate;
static TKcAudio *s_pAudio;

static const TKcRomInfo s_RomInfo[KcRomCount] =
{
	{ "caos42_c000.bin", 0x1000, 0x57D9AB02, true },
	{ "caos42_e000.bin", 0x2000, 0xEE273933, true },
	{ "basic_c000.bin",  0x2000, 0xDFE34B08, true },
	{ "m012.bin",	     0x2000, 0x02263B40, false },
	{ "m026.bin",	     0x2000, 0x501DFA5F, false },
	{ "m027.bin",	     0x2000, 0x16A61A21, false },
};

static const struct
{
	const char *pName;
	kc85_module_type_t Type;
	int nRom;
}
s_Modules[KcModCount] =
{
	{ "leer",			KC85_MODULE_NONE,		-1 },
	{ "M022  16 KB RAM",		KC85_MODULE_M022_16KBYTE,	-1 },
	{ "M011  64 KB RAM",		KC85_MODULE_M011_64KBYE,	-1 },
	{ "M026  FORTH",		KC85_MODULE_M026_FORTH,		KcRomM026 },
	{ "M027  Entwicklung (EDAS)",	KC85_MODULE_M027_DEVELOPMENT,	KcRomM027 },
	{ "M012  TEXOR",		KC85_MODULE_M012_TEXOR,		KcRomM012 },
};

static void Audio (const float *pSamples, int nSamples, void *pUser)
{
	(void) pUser;
	if (s_pAudio) s_pAudio (pSamples, nSamples);
}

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
	s_Rom[nRom].ptr = (void *) pData;
	s_Rom[nRom].size = nSize;
}

static void PowerOn (void)
{
	kc85_desc_t Desc;
	memset (&Desc, 0, sizeof Desc);
	Desc.audio.callback.func = Audio;
	Desc.audio.num_samples = 64;
	Desc.audio.sample_rate = (int) s_nSampleRate;
	Desc.audio.volume = 0.4f;
	Desc.roms.caos42c = s_Rom[KcRomCaosC];
	Desc.roms.caos42e = s_Rom[KcRomCaosE];
	Desc.roms.kcbasic = s_Rom[KcRomBasic];
	kc85_init (&s_KC, &Desc);

	for (unsigned i = 0; i < 2; i++)
	{
		unsigned m = s_nModule[i];
		uint8_t nAddr = i ? 0x0C : 0x08;
		if (m == KcModNone || !KcModuleAvailable (m)) continue;
		if (s_Modules[m].nRom < 0) kc85_insert_ram_module (&s_KC, nAddr, s_Modules[m].Type);
		else kc85_insert_rom_module (&s_KC, nAddr, s_Modules[m].Type, s_Rom[s_Modules[m].nRom]);
	}
}

bool KcInit (unsigned nSampleRate, TKcAudio *pAudio)
{
	if (!s_Rom[KcRomCaosC].ptr || !s_Rom[KcRomCaosE].ptr || !s_Rom[KcRomBasic].ptr) return false;
	s_nSampleRate = nSampleRate;
	s_pAudio = pAudio;
	PowerOn ();
	return true;
}

void KcSetSampleRate (unsigned nSampleRate)
{
	s_nSampleRate = nSampleRate;
	s_KC.beeper_1.period = s_KC.beeper_2.period = KC85_FREQUENCY * BEEPER_FIXEDPOINT_SCALE / nSampleRate;
}

void KcReset (void)		{ PowerOn (); }

void KcSetLine85_3 (bool bOn)
{
	s_bLine85_3 = bOn;
}

unsigned KcFrameUs (void)
{
	return (unsigned) ((uint64_t) (s_bLine85_3 ? 112 : 113) * KC85_NUM_SCANLINES * 1000000 / KC85_FREQUENCY);
}

// Ends exactly after the last visible line. The picture is then always one
// whole frame, not the parts of two with a seam that wanders.
void KcRunFrame (void)
{
	if (s_KC.video.h_tick == 0) s_nLineTicks = s_bLine85_3 ? 112 : 113;	// only between lines
	unsigned nLines = (KC85_DISPLAY_HEIGHT + KC85_NUM_SCANLINES - s_KC.video.v_count) % KC85_NUM_SCANLINES;
	if (nLines == 0) nLines = KC85_NUM_SCANLINES;
	uint64_t pins = s_KC.pins;
	for (unsigned n = nLines * s_nLineTicks - s_KC.video.h_tick; n > 0; n--) pins = _kc85_tick (&s_KC, pins);
	s_KC.pins = pins;
	kbd_update (&s_KC.kbd, KcFrameUs ());
	_kc85_handle_keyboard (&s_KC);
}

const uint8_t *KcPicture (void)	{ return s_KC.fb; }
uint8_t KcPeek (uint16_t nAddr)	{ return mem_rd (&s_KC.mem, nAddr); }

const uint32_t *KcPalette (void)
{
	return (const uint32_t *) kc85_display_info (&s_KC).palette.ptr;
}

void KcKey (uint8_t nCode, bool bDown)
{
	if (nCode == 0) return;
	if (bDown) kc85_key_down (&s_KC, nCode);
	else kc85_key_up (&s_KC, nCode);
}

int KcLoad (const void *pData, size_t nSize, bool bStart, bool *pbStarted)
{
	chips_range_t Data = { (void *) pData, nSize };
	bool bTap = kc85_is_valid_kctap (Data);
	*pbStarted = false;
	if (!bTap && !kc85_is_valid_kcc (Data)) return KcLoadUnknown;

	const uint8_t *h = (const uint8_t *) pData + (bTap ? 17 : 0);	// KCC header
	unsigned nEnd = h[19] | h[20] << 8;
	if (nEnd > 0xFF00) return KcLoadBadAddress;	// the TAP loader works in blocks and would wrap
	if (!kc85_quickload (&s_KC, Data, bStart)) return KcLoadUnknown;
	*pbStarted = bStart && h[16] > 2;
	return KcLoadOK;
}

bool KcModuleAvailable (unsigned nModule)
{
	return nModule < KcModCount && (s_Modules[nModule].nRom < 0 || s_Rom[s_Modules[nModule].nRom].ptr);
}

const char *KcModuleName (unsigned nModule)
{
	return nModule < KcModCount ? s_Modules[nModule].pName : "?";
}

void KcSetModule (unsigned nSlot, unsigned nModule)
{
	if (nSlot < 2 && nModule < KcModCount) s_nModule[nSlot] = nModule;
}
