//
// kcmodel.inc -- chips kc85.h for one model. Everything is static or renamed,
// so both models fit into one program.
//
#include "kcmodel.h"
#include <string.h>

#ifndef NDEBUG
#define NDEBUG		// kc85.h has one plain assert()
#endif
#include <assert.h>

#define CHIPS_IMPL
#define CHIPS_ASSERT(c) ((void) 0)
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
static TKcAudio *s_pAudio;

static const struct { kc85_module_type_t Type; int nRom; } s_Modules[KcModCount] =
{
	{ KC85_MODULE_NONE,		-1 },
	{ KC85_MODULE_M022_16KBYTE,	-1 },
	{ KC85_MODULE_M011_64KBYE,	-1 },
	{ KC85_MODULE_M026_FORTH,	KcRomM026 },
	{ KC85_MODULE_M027_DEVELOPMENT,	KcRomM027 },
	{ KC85_MODULE_M012_TEXOR,	KcRomM012 },
};

static void Audio (const float *pSamples, int nSamples, void *pUser)
{
	(void) pUser;
	if (s_pAudio) s_pAudio (pSamples, nSamples);
}

static chips_range_t Rom (const TKcSetup *p, unsigned nRom)
{
	chips_range_t r = { (void *) p->pRom[nRom], p->nRomSize[nRom] };
	return r;
}

static void PowerOn (const TKcSetup *p)
{
	kc85_desc_t Desc;
	memset (&Desc, 0, sizeof Desc);
	s_pAudio = p->pAudio;
	Desc.audio.callback.func = Audio;
	Desc.audio.num_samples = 64;
	Desc.audio.sample_rate = (int) p->nSampleRate;
	Desc.audio.volume = 0.4f;
#ifdef CHIPS_KC85_TYPE_3
	Desc.roms.caos31 = Rom (p, KcRomCaos31);
#else
	Desc.roms.caos42c = Rom (p, KcRomCaosC);
	Desc.roms.caos42e = Rom (p, KcRomCaosE);
#endif
	Desc.roms.kcbasic = Rom (p, KcRomBasic);
	kc85_init (&s_KC, &Desc);

	for (unsigned i = 0; i < 2; i++)
	{
		unsigned m = p->nModule[i];
		uint8_t nAddr = i ? 0x0C : 0x08;
		if (m == KcModNone || m >= KcModCount) continue;
		if (s_Modules[m].nRom < 0) kc85_insert_ram_module (&s_KC, nAddr, s_Modules[m].Type);
		else if (p->pRom[s_Modules[m].nRom])
			kc85_insert_rom_module (&s_KC, nAddr, s_Modules[m].Type, Rom (p, s_Modules[m].nRom));
	}
}

static unsigned LineTicks (bool bLine85_3)
{
#ifdef CHIPS_KC85_TYPE_3
	(void) bLine85_3;
	return KC85_SCANLINE_TICKS;
#else
	return bLine85_3 ? 112 : 113;
#endif
}

static unsigned FrameUs (bool bLine85_3)
{
	return (unsigned) ((uint64_t) LineTicks (bLine85_3) * KC85_NUM_SCANLINES * 1000000 / KC85_FREQUENCY);
}

// Ends exactly after the last visible line. The picture is then always one
// whole frame, not the parts of two with a seam that wanders.
static void RunFrame (bool bLine85_3)
{
#ifndef CHIPS_KC85_TYPE_3
	if (s_KC.video.h_tick == 0) s_nLineTicks = LineTicks (bLine85_3);	// only between lines
#endif
	unsigned nLines = (KC85_DISPLAY_HEIGHT + KC85_NUM_SCANLINES - s_KC.video.v_count) % KC85_NUM_SCANLINES;
	if (nLines == 0) nLines = KC85_NUM_SCANLINES;
	uint64_t pins = s_KC.pins;
	for (unsigned n = nLines * KC85_SCANLINE_TICKS - s_KC.video.h_tick; n > 0; n--) pins = _kc85_tick (&s_KC, pins);
	s_KC.pins = pins;
	kbd_update (&s_KC.kbd, FrameUs (bLine85_3));
	_kc85_handle_keyboard (&s_KC);
}

static const uint8_t *Picture (void)	{ return s_KC.fb; }
static uint8_t Peek (uint16_t nAddr)	{ return mem_rd (&s_KC.mem, nAddr); }

static const uint32_t *Palette (void)
{
	return (const uint32_t *) kc85_display_info (&s_KC).palette.ptr;
}

static void SetSampleRate (unsigned nSampleRate)
{
	s_KC.beeper_1.period = s_KC.beeper_2.period = KC85_FREQUENCY * BEEPER_FIXEDPOINT_SCALE / nSampleRate;
}

static void Key (uint8_t nCode, bool bDown)
{
	if (bDown) kc85_key_down (&s_KC, nCode);
	else kc85_key_up (&s_KC, nCode);
}

static int Load (const void *pData, size_t nSize, bool bStart, bool *pbStarted)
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

const TKcModel KC_MODEL =
{
	PowerOn, RunFrame, FrameUs, Picture, Palette, Key, Load, SetSampleRate, Peek
};
