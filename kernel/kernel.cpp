//
// kernel.cpp -- BM-KC85/4: a KC85/4 without an operating system on the Pi
//
#include "kernel.h"
#include "kccore.h"
#include "keymap.h"
#include "storage.h"
#include <circle/font.h>
#include <circle/bcm2835.h>
#include <circle/bcmpropertytags.h>
#include <circle/machineinfo.h>
#include <circle/memio.h>
#include <circle/startup.h>
#include <circle/string.h>
#include <circle/synchronize.h>
#include <circle/util.h>
#include <circle/sound/pwmsoundbasedevice.h>
#include <circle/sound/hdmisoundbasedevice.h>
#if RASPPI >= 4 || defined (TEST_USB_SOUND)	// Circle has USB sound for the Pi 4/400 only
#define USB_SOUND
#include <circle/sound/usbsoundbasedevice.h>
#include <circle/usb/usbaudiostreaming.h>
#endif
#include <fatfs/ff.h>

static const char From[] = "kernel";

// The KC picture is drawn with doubled pixels into a small screen of the
// monitor's shape; the GPU scales that to the real resolution. So every
// monitor keeps the mode it likes best.
#define PAGES		3

#define SETTINGS_FILE	"SD:/sys/kc85.ini"
#define HDMI_FILE	"SD2:/hdmi.txt"
// CAOS 4.2 takes keys after about 2.2 s, CAOS 3.1 after 6 s
#define BOOT_FRAMES	(KcModel () == KcModel3 ? 320u : 140u)

CKernel *CKernel::s_pThis = nullptr;

static u8 s_MenuPicture[MENU_WIDTH * MENU_HEIGHT];
static u32 s_Palette[3][128];		// [brightness of the line][index]
static TScaleMap s_MapKC, s_MapMenu;	// picture wider or narrower, see scale.h

CKernel::CKernel (void)
:	m_CPUThrottle (CPUSpeedMaximum),
	m_Timer (&m_Interrupt),
	m_LogBuffer (&m_Serial),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_pFrameBuffer (nullptr),
	m_nPage (0),
	m_nShape (ShapeAuto),
	m_nRefreshUs (0),
	m_bVSync (false),
	m_pSound (nullptr),
	m_nSampleRate (48000),
	m_bMute (false),
	m_bUSBSound (false),
	m_bUSBFailed (false),
	m_pKeyboard (nullptr),
	m_nFrameTicks (0)
{
	s_pThis = this;
	MenuDefaults (&m_Settings);
}

// ---------------- picture ----------------

// shape of the panel: the monitor's own resolution, else its size in cm
static bool GetPanel (unsigned *pWidth, unsigned *pHeight)
{
	CBcmPropertyTags Tags;
	TPropertyTagEDIDBlock EDID;
	EDID.nBlockNumber = EDID_FIRST_BLOCK;
	if (   !Tags.GetTag (PROPTAG_GET_EDID_BLOCK, &EDID, sizeof EDID, 4)
	    || EDID.nStatus != EDID_STATUS_SUCCESS) return false;
	const u8 *b = EDID.Block;
	if (b[0] != 0 || b[1] != 0xFF || b[7] != 0) return false;
	unsigned w = b[56] | (b[58] & 0xF0) << 4, h = b[59] | (b[61] & 0xF0) << 4;
	if ((b[54] | b[55]) == 0 || w == 0 || h == 0) { w = b[21]; h = b[22]; }
	if (w == 0 || h == 0 || w > 4 * h || h > 4 * w) return false;
	*pWidth = w;
	*pHeight = h;
	return true;
}

// also called again when the shape is changed in the menu
bool CKernel::InitScreen (void)
{
	unsigned w = 1280, h = 720, pw = 0, ph = 0;
	if (m_pFrameBuffer)			// later the firmware names our own screen instead
	{
		w = m_nMonitorWidth;
		h = m_nMonitorHeight;
	}
	else
	{
		CBcmFrameBuffer Probe (0, 0, 32);	// 0: what the monitor runs at
		if (Probe.GetWidth () && Probe.GetHeight ()) { w = Probe.GetWidth (); h = Probe.GetHeight (); }
	}
	if (!GetPanel (&pw, &ph)) pw = ph = 0;
	m_nShape = m_Settings.nShape;
	ScaleLayout (w, h, pw, ph, m_nShape, &m_Layout);
	ScaleMap (&s_MapKC, KC_WIDTH, m_Layout.nPicWidth);
	ScaleMap (&s_MapMenu, MENU_WIDTH, m_Layout.nPicWidth);
	unsigned nWidth = m_Layout.nWidth, nHeight = m_Layout.nHeight;

	delete m_pFrameBuffer;
	m_nPage = 0;
	m_pFrameBuffer = new CBcmFrameBuffer (nWidth, nHeight, 32, nWidth, nHeight * PAGES);
	if (!m_pFrameBuffer || !m_pFrameBuffer->Initialize ()) return false;
	m_nOffsetX = (nWidth - m_Layout.nPicWidth) / 2 & ~1u;	// 64 bit writes need even pixels
	m_nOffsetY = (nHeight - KC_HEIGHT * m_Layout.nRepeat) / 2;
	memset ((void *) (uintptr) m_pFrameBuffer->GetBuffer (), 0, (size_t) m_pFrameBuffer->GetPitch () * nHeight * PAGES);
	m_nMonitorWidth = w;
	m_nMonitorHeight = h;
	m_Logger.Write (From, LogNotice, "signal %ux%u, panel %ux%u, shape %u: screen %ux%u, picture %ux%u", w, h, pw, ph,
			m_nShape, nWidth, nHeight, m_Layout.nPicWidth, KC_HEIGHT * m_Layout.nRepeat);

	static const unsigned Light[3] = { 256, 166, 90 };	// scanlines: off, light, strong
	const uint32_t *p = KcPalette ();
	for (unsigned l = 0; l < 3; l++)
		for (unsigned i = 0; i < 128; i++)	// 0xAABBGGRR -> 0xAARRGGBB
		{
			u32 c = (i & 63) < 36 ? p[i & 63] : 0;
			unsigned f = i & MENU_DIM ? Light[l] * 2 / 5 : Light[l];
			u32 r = (c & 0xFF) * f >> 8, g = (c >> 8 & 0xFF) * f >> 8, b = (c >> 16 & 0xFF) * f >> 8;
			s_Palette[l][i] = 0xFF000000 | r << 16 | g << 8 | b;
		}
	return true;
}

// three pages: the one drawn now is neither shown nor waiting to be shown
u8 *CKernel::NextPage (void)
{
	m_nPage = (m_nPage + 1) % PAGES;
	return (u8 *) (uintptr) m_pFrameBuffer->GetBuffer ()
	       + (size_t) (m_nPage * m_pFrameBuffer->GetHeight () + m_nOffsetY) * m_pFrameBuffer->GetPitch ()
	       + m_nOffsetX * 4;
}

void CKernel::FlipPage (void)
{
	DataSyncBarrier ();
	m_pFrameBuffer->SetVirtualOffset (0, m_nPage * m_pFrameBuffer->GetHeight ());
}

// any size: lines are made in normal memory and then copied
void CKernel::DrawPicture (const u8 *pPicture, unsigned nSourcePitch, const TScaleMap *pMap, const u32 *pLower)
{
	static u32 Line[SCALE_MAX_WIDTH] __attribute__ ((aligned (64)));
	unsigned nPitch = m_pFrameBuffer->GetPitch (), n = m_Layout.nRepeat;
	u8 *pDest = NextPage ();
	for (unsigned y = 0; y < KC_HEIGHT; y++, pPicture += nSourcePitch)
	{
		ScaleLine (pMap, Line, pPicture, s_Palette[0]);
		for (unsigned i = 0; i < n; i++, pDest += nPitch)
		{
			if (i == n / 2 && pLower != s_Palette[0]) ScaleLine (pMap, Line, pPicture, pLower);
			const u64 *s = (const u64 *) Line;
			u64 *d = (u64 *) pDest;
			for (unsigned x = 0; x < pMap->nWidth / 2; x++) d[x] = s[x];
		}
	}
	FlipPage ();
}

void CKernel::ShowKC (void)
{
	if (m_Layout.nPicWidth != 2 * KC_WIDTH || m_Layout.nRepeat != 2)
	{
		DrawPicture (KcPicture (), KC_FB_PITCH, &s_MapKC, s_Palette[m_Settings.nScanlines % 3]);
		return;
	}
	const u8 *pPicture = KcPicture ();
	const u32 *pUpper = s_Palette[0], *pLower = s_Palette[m_Settings.nScanlines % 3];
	unsigned nPitch = m_pFrameBuffer->GetPitch ();
	u8 *pDest = NextPage ();
	for (unsigned y = 0; y < KC_HEIGHT; y++, pDest += 2 * nPitch)
	{
		const u8 *s = pPicture + y * KC_FB_PITCH;
		u64 *d1 = (u64 *) pDest, *d2 = (u64 *) (pDest + nPitch);
		for (unsigned x = 0; x < KC_WIDTH; x++) { u64 c = pUpper[s[x] & 63]; d1[x] = c << 32 | c; }
		for (unsigned x = 0; x < KC_WIDTH; x++) { u64 c = pLower[s[x] & 63]; d2[x] = c << 32 | c; }
	}
	FlipPage ();
}

void CKernel::ShowMenuPicture (void)
{
	if (m_Layout.nPicWidth != MENU_WIDTH || m_Layout.nRepeat != 2)
	{
		DrawPicture (s_MenuPicture, MENU_WIDTH, &s_MapMenu, s_Palette[0]);
		return;
	}
	unsigned nPitch = m_pFrameBuffer->GetPitch ();
	u8 *pDest = NextPage ();
	for (unsigned y = 0; y < 2 * MENU_HEIGHT; y++, pDest += nPitch)
	{
		const u8 *s = s_MenuPicture + y / 2 * MENU_WIDTH;
		u32 *d = (u32 *) pDest;
		for (unsigned x = 0; x < MENU_WIDTH; x++) d[x] = s_Palette[0][s[x] & 127];
	}
	FlipPage ();
}

void CKernel::MeasureRefresh (void)
{
	if (!m_pFrameBuffer->WaitForVerticalSync ()) return;
	u64 nStart = CTimer::GetClockTicks64 ();
	for (unsigned i = 0; i < 12; i++) if (!m_pFrameBuffer->WaitForVerticalSync ()) return;
	unsigned nUs = (unsigned) ((CTimer::GetClockTicks64 () - nStart) / 12);
	if (nUs < 8000 || nUs > 50000) return;		// no real answer (QEMU)
	m_nRefreshUs = nUs;
	m_bVSync = nUs > 19800 && nUs < 20200;
	m_Logger.Write (From, LogNotice, "monitor refresh %u us%s", nUs, m_bVSync ? ", vsync" : "");
}

void CKernel::Message (const char *pTitle, const char *pText)
{
	MenuDrawMessage (s_MenuPicture, pTitle, pText);
	for (unsigned i = 0; i < PAGES; i++) ShowMenuPicture ();	// stays: on every page
}

// ---------------- start ----------------

boolean CKernel::Initialize (void)
{
	m_Serial.Initialize (115200);
	if (!m_Logger.Initialize (&m_LogBuffer)) return FALSE;
	if (!m_Interrupt.Initialize ()) return FALSE;
	if (!m_Timer.Initialize ()) return FALSE;
	m_Logger.Write (From, LogNotice, "BM-KC85/4 " KC_VERSION ", built " __DATE__ " " __TIME__ ", %s",
			CMachineInfo::Get ()->GetMachineName ());

	if (!InitScreen ())
	{
		m_Logger.Write (From, LogError, "no screen");
		m_ActLED.Blink (10);
		return FALSE;
	}
	return TRUE;
}

// ---------------- ROMs: folder rom ----------------

static u8 s_Rom[KcRomCount][8192];

// Circle's 8x8 font (Latin-1) for messages while there is no CAOS ROM
static void SetStartFont (void)
{
	static u8 Font[256 * 8];
	for (unsigned c = Font8x8.first_char; c <= Font8x8.last_char && c < 256; c++)
	{
		memcpy (Font + c * 8, (const u8 *) Font8x8.data + (c - Font8x8.first_char) * 8, 8);
	}
	static const u8 Umlauts[4][2] = { { '{', 0xE4 }, { '|', 0xF6 }, { '}', 0xFC }, { '~', 0xDF } };
	for (const auto &U : Umlauts) memcpy (Font + U[0] * 8, Font + U[1] * 8, 8);
	MenuSetFont (Font);
}

bool CKernel::LoadRoms (void)
{
	bool bHave[KcRomCount] = { false };
	static u8 Buffer[8192];

	// any file name: known by the contents
	DIR Dir;
	FILINFO Info;
	if (f_opendir (&Dir, "SD:/rom") == FR_OK)
	{
		while (f_readdir (&Dir, &Info) == FR_OK && Info.fname[0])
		{
			if ((Info.fattrib & AM_DIR) || (Info.fsize != 4096 && Info.fsize != 8192)) continue;
			CString Path;
			Path.Format ("SD:/rom/%s", Info.fname);
			int nSize = StorageLoad (Path, Buffer, sizeof Buffer);
			int r = nSize > 0 ? KcFindRom (Buffer, nSize) : -1;
			if (r < 0 || bHave[r]) continue;
			memcpy (s_Rom[r], Buffer, nSize);
			KcSetRom (r, s_Rom[r], nSize);
			bHave[r] = true;
		}
		f_closedir (&Dir);
	}

	CString Missing[KcModelCount];
	for (unsigned r = 0; r < KcRomCount; r++)
	{
		const TKcRomInfo *p = KcRomInfo (r);
		if (!bHave[r])		// other contents (changed ROM): the right name and size are enough
		{
			CString Path;
			Path.Format ("SD:/rom/%s", p->pName);
			if (StorageLoad (Path, s_Rom[r], sizeof s_Rom[r]) == (int) p->nSize)
			{
				KcSetRom (r, s_Rom[r], p->nSize);
				bHave[r] = true;
				m_Logger.Write (From, LogNotice, "%s: unknown version, used", p->pName);
			}
		}
		if (bHave[r]) continue;
		m_Logger.Write (From, p->nModels ? LogWarning : LogNotice, "%s: not there", p->pName);
		for (unsigned m = 0; m < KcModelCount; m++)
		{
			if (!(p->nModels >> m & 1)) continue;
			CString Line;
			Line.Format ("  %s\n", p->pName);
			Missing[m].Append (Line);
		}
	}
	// one complete model is enough
	if (KcModelAvailable (KcModel4) || KcModelAvailable (KcModel3))
	{
		MenuFontFromCaos (s_Rom[bHave[KcRomCaosE] ? KcRomCaosE : KcRomCaos31]);
		return true;
	}
	CString Text;
	Text.Format ("F}r den KC85/4 fehlt:\n%soder f}r den KC85/3:\n%s\n"
		     "SD-Karte in den PC oder Mac stecken und\n"
		     "die Dateien auf das Laufwerk KC85 in\n"
		     "den Ordner rom kopieren.", (const char *) Missing[KcModel4], (const char *) Missing[KcModel3]);
	Message ("ROMs fehlen", Text);
	return false;
}

// keyboard events, from the USB interrupt to the main loop
struct TKeyEvent { bool bDown; u8 ucUsage, ucModifiers; };
static TKeyEvent s_Keys[64];
static volatile unsigned s_nKeyIn, s_nKeyOut;

// ---------------- HDMI mode: hdmi.txt ----------------

bool CKernel::SaveHdmi (void)
{
	char Text[512];
	unsigned n = HdmiBuild (&m_Hdmi, Text);
	bool bOK = StorageSave (HDMI_FILE, Text, n);
	m_Logger.Write (From, bOK ? LogNotice : LogError, "hdmi: %s, %s, status %u%s", HdmiName (m_Hdmi.nResolution),
			m_Hdmi.n60Hz ? "60 Hz" : "50 Hz", m_Hdmi.nStatus, bOK ? "" : " NOT saved");
	return bOK;
}

void CKernel::CheckHdmi (void)
{
	if (m_Hdmi.nStatus == HdmiOK) return;
	bool bKeep = false;
	if (m_Hdmi.nStatus == HdmiNew)
	{
		// if the power is cut now because the screen stays dark, the next start goes back
		m_Hdmi.nStatus = HdmiTrying;
		if (!SaveHdmi ()) return;
		unsigned nStart = CTimer::GetClockTicks (), nShown = 0;
		for (;;)
		{
			UpdateKeyboard ();
			unsigned nSeconds = (CTimer::GetClockTicks () - nStart) / 1000000;
			if (nSeconds >= 25) break;
			if (25 - nSeconds != nShown)
			{
				nShown = 25 - nSeconds;
				char Now[48];
				Info (MenuInfoMonitor, Now, sizeof Now);
				CString Text;
				Text.Format ("Gew{hlt:  %s, %s\nL{uft:    %s\n\nIst das Bild in Ordnung?\n\n"
					     "Enter    behalten\nEsc      altes Bild zur}ck\n\nOhne Taste zur}ck in %u Sekunden",
					     HdmiName (m_Hdmi.nResolution),
					     m_Hdmi.nResolution == HDMI_AUTO ? "wie Monitor" : m_Hdmi.n60Hz ? "60 Hz" : "50 Hz",
					     Now, nShown);
				Message ("Neues Bild", Text);
			}
			bool bBack = false;
			while (s_nKeyOut != s_nKeyIn)
			{
				TKeyEvent E = s_Keys[s_nKeyOut];
				s_nKeyOut = (s_nKeyOut + 1) % 64;
				if (!E.bDown) continue;
				if (E.ucUsage == 0x28 || E.ucUsage == 0x58) bKeep = true;
				if (E.ucUsage == 0x29) bBack = true;
			}
			if (bKeep || bBack) break;
			m_Timer.MsDelay (10);
		}
	}
	m_Hdmi.nStatus = HdmiOK;
	if (!bKeep)
	{
		m_Hdmi.nResolution = m_Hdmi.nOldResolution;
		m_Hdmi.n60Hz = m_Hdmi.nOld60Hz;
	}
	if (SaveHdmi () && !bKeep) RestartPi ();
}

// ---------------- settings: sys/kc85.ini ----------------

static const char *const s_SoundNames[MenuSoundCount] = { "auto", "klinke", "hdmi", "usb", "aus" };
static const char *const s_ScanNames[MenuScanCount] = { "aus", "leicht", "stark" };
static const char *const s_ShapeNames[ShapeCount] = { "auto", "5:4", "4:3", "16:10", "16:9", "signal" };
static const char *const s_ModuleNames[KcModCount] = { "leer", "m022", "m011", "m026", "m027", "m012" };

static unsigned FindName (const char *pValue, const char *const *ppNames, unsigned nCount, unsigned nDefault)
{
	for (unsigned i = 0; i < nCount; i++) if (strcasecmp (pValue, ppNames[i]) == 0) return i;
	return nDefault;
}

void CKernel::LoadSettings (void)
{
	static char Text[2048];
	int nSize = StorageLoad (SETTINGS_FILE, Text, sizeof Text - 1);
	if (nSize > 0)
	{
		Text[nSize] = 0;
		char *pSave;
		for (char *p = strtok_r (Text, "\r\n", &pSave); p; p = strtok_r (nullptr, "\r\n", &pSave))
		{
			char *pValue = strchr (p, '=');
			if (!pValue) continue;
			*pValue++ = 0;
			if (strcmp (p, "modul08") == 0)
				m_Settings.nModule[0] = FindName (pValue, s_ModuleNames, KcModCount, KcModNone);
			else if (strcmp (p, "modul0c") == 0)
				m_Settings.nModule[1] = FindName (pValue, s_ModuleNames, KcModCount, KcModNone);
			else if (strcmp (p, "ton") == 0)
				m_Settings.nSound = FindName (pValue, s_SoundNames, MenuSoundCount, MenuSoundAuto);
			else if (strcmp (p, "scanlines") == 0)
				m_Settings.nScanlines = FindName (pValue, s_ScanNames, MenuScanCount, MenuScanOff);
			else if (strcmp (p, "monitorform") == 0)
				m_Settings.nShape = FindName (pValue, s_ShapeNames, ShapeCount, ShapeAuto);
			else if (strcmp (p, "rechner") == 0)
				m_Settings.nModel = strcmp (pValue, "kc85/3") == 0 ? KcModel3 : KcModel4;
			else if (strcmp (p, "sprache") == 0)
				m_Settings.nLanguage = strcasecmp (pValue, "english") == 0 ? MenuEnglish : MenuGerman;
			else if (strcmp (p, "bildtakt") == 0)
				m_Settings.nLine85_3 = strcmp (pValue, "kc85/3") == 0;
			else if (strcmp (p, "lautstaerke") == 0)
			{
				unsigned n = (unsigned) strtoul (pValue, nullptr, 10);
				m_Settings.nVolume = n <= 10 ? n : 10;
			}
		}
	}
	KcSetLine85_3 (m_Settings.nLine85_3);
	if (!KcModelAvailable (m_Settings.nModel)) m_Settings.nModel = m_Settings.nModel == KcModel4 ? KcModel3 : KcModel4;
	KcSetModel (m_Settings.nModel);
	for (unsigned i = 0; i < 2; i++)
	{
		if (!KcModuleAvailable (m_Settings.nModule[i])) m_Settings.nModule[i] = KcModNone;
		KcSetModule (i, m_Settings.nModule[i]);
	}
}

bool CKernel::SaveSettings (void)
{
	const TSettings &S = s_pThis->m_Settings;
	CString Text;
	Text.Format ("modul08=%s\r\nmodul0c=%s\r\nton=%s\r\nlautstaerke=%u\r\nscanlines=%s\r\nmonitorform=%s\r\nbildtakt=%s\r\nrechner=%s\r\nsprache=%s\r\n",
		     s_ModuleNames[S.nModule[0]], s_ModuleNames[S.nModule[1]], s_SoundNames[S.nSound],
		     S.nVolume, s_ScanNames[S.nScanlines], s_ShapeNames[S.nShape],
		     S.nLine85_3 ? "kc85/3" : "kc85/4", S.nModel == KcModel3 ? "kc85/3" : "kc85/4",
		     S.nLanguage == MenuEnglish ? "english" : "deutsch");
	bool bOK = StorageSave (SETTINGS_FILE, (const char *) Text, Text.GetLength ());
	// a new HDMI mode is written as "to be tried"; the running one stays in m_Hdmi
	static bool s_bPending = false;
	THdmiMode Running = s_pThis->m_Hdmi;
	bool bNew = S.nResolution != Running.nResolution || S.n60Hz != Running.n60Hz;
	if (bNew || s_bPending)
	{
		s_pThis->m_Hdmi = { S.nResolution, S.n60Hz, Running.nResolution, Running.n60Hz,
				    (unsigned) (bNew ? HdmiNew : HdmiOK) };
		if (s_pThis->SaveHdmi ()) s_bPending = bNew;
		else bOK = false;
		s_pThis->m_Hdmi = Running;
	}
	s_pThis->m_Logger.Write (From, bOK ? LogNotice : LogError, "settings %s", bOK ? "saved" : "NOT saved");
	return bOK;
}

// ---------------- sound ----------------

static bool BoardHasAudioJack (void)
{
	switch (CMachineInfo::Get ()->GetMachineModel ())
	{
	case MachineModel3B:
	case MachineModel3BPlus:
	case MachineModel3APlus:
	case MachineModel4B:
		return true;
	default:
		return false;
	}
}

void CKernel::StartSound (void)
{
	unsigned nMode = m_Settings.nSound;
	if (strcmp (m_Options.GetSoundDevice (), "none") == 0) nMode = MenuSoundOff;
	if (nMode == MenuSoundOff)
	{
		m_Logger.Write (From, LogNotice, "sound off");
		return;
	}
#ifndef USB_SOUND
	if (nMode == MenuSoundUSB) nMode = MenuSoundAuto;	// settings from a card used in a Pi 4
#endif
	if (nMode == MenuSoundUSB)
	{
		m_bUSBSound = true;		// UpdateUSBSound() starts it when the card is there
		m_Logger.Write (From, LogNotice, "sound: USB");
		return;
	}
	bool bJack = BoardHasAudioJack () && nMode != MenuSoundHDMI;
	if (bJack) m_pSound = new CPWMSoundBaseDevice (&m_Interrupt, m_nSampleRate, 1024);
	else m_pSound = new CHDMISoundBaseDevice (&m_Interrupt, m_nSampleRate, 384 * 4);
	m_pSound->SetWriteFormat (SoundFormatSigned16, 2);
	if (!m_pSound->AllocateQueueFrames (m_nSampleRate / 5) || !m_pSound->Start ())
	{
		m_Logger.Write (From, LogWarning, "sound (%s) does not start", bJack ? "jack" : "HDMI");
		m_pSound = nullptr;		// not deleted: an interrupt may still be on its way
		return;
	}
	m_Logger.Write (From, LogNotice, "sound: %s", bJack ? "jack" : "HDMI");
}

#ifdef USB_SOUND

// the output interface of the first USB sound card
static CUSBAudioStreamingDevice *FindUSBSound (void)
{
	for (unsigned i = 1; i <= 8; i++)
	{
		CString Name;
		Name.Format ("uaudio1-%u", i);
		CUSBAudioStreamingDevice *p =
			(CUSBAudioStreamingDevice *) CDeviceNameService::Get ()->GetDevice (Name, FALSE);
		if (!p) break;
		if (p->GetDeviceInfo ().IsOutput) return p;
	}
	return nullptr;
}

bool CKernel::HasUSBSound (void)
{
	return FindUSBSound () != nullptr;
}

void CKernel::UpdateUSBSound (void)
{
	if (!m_bUSBSound) return;
	if (m_pSound)
	{
		if (m_pSound->IsActive ()) return;
		m_Logger.Write (From, LogNotice, "USB sound card gone");	// Circle has stopped it
		delete m_pSound;
		m_pSound = nullptr;
	}
	CUSBAudioStreamingDevice *pCard = FindUSBSound ();
	if (!pCard) { m_bUSBFailed = false; return; }
	if (m_bUSBFailed) return;

	// 48 kHz if the card can do it, else 44.1 kHz
	CUSBAudioStreamingDevice::TDeviceInfo Info = pCard->GetDeviceInfo ();
	bool b48 = false, b44 = false;
	for (unsigned i = 0; i < Info.SampleRateRanges; i++)
	{
		unsigned nMin = Info.SampleRateRange[i].Min, nMax = Info.SampleRateRange[i].Max;
		if (nMin <= 48000 && 48000 <= nMax) b48 = true;
		if (nMin <= 44100 && 44100 <= nMax) b44 = true;
	}
	unsigned nRate = b48 || !b44 ? 48000 : 44100;

	CSoundBaseDevice *pSound = new CUSBSoundBaseDevice (nRate);
	pSound->SetWriteFormat (SoundFormatSigned16, 2);
	if (!pSound->AllocateQueueFrames (nRate / 5) || !pSound->Start ())
	{
		m_Logger.Write (From, LogWarning, "USB sound card does not start (%u Hz, %u channels)", nRate, Info.NumChannels);
		delete pSound;
		m_bUSBFailed = true;
		return;
	}
	// cards often start muted or very quiet; the volume is set in the menu
	CSoundController *pControl = pSound->GetController ();
	if (pControl)
	{
		const CSoundController::TJack Jack = CSoundController::JackDefaultOut;
		const CSoundController::TChannel All = CSoundController::ChannelAll;
		if (pControl->GetControlInfo (CSoundController::ControlMute, Jack, All).Supported)
			pControl->SetControl (CSoundController::ControlMute, Jack, All, 0);
		CSoundController::TControlInfo V = pControl->GetControlInfo (CSoundController::ControlVolume, Jack, All);
		if (V.Supported)
		{
			int ndB = V.RangeMax < 0 ? V.RangeMax : V.RangeMin > 0 ? V.RangeMin : 0;
			pControl->SetControl (CSoundController::ControlVolume, Jack, All, ndB);
		}
	}
	m_nSampleRate = nRate;
	KcSetSampleRate (nRate);
	m_pSound = pSound;
	m_Logger.Write (From, LogNotice, "USB sound card plays, %u Hz, %u channels", nRate, Info.NumChannels);
}

#else

bool CKernel::HasUSBSound (void)	{ return false; }
void CKernel::UpdateUSBSound (void)	{}

#endif

void CKernel::Audio (const float *pSamples, int nSamples)
{
	CKernel *t = s_pThis;
	if (!t->m_pSound || t->m_bMute) return;
	s16 Buffer[2 * 128];
	if (nSamples > 128) nSamples = 128;
	float fScale = 32000.0f * t->m_Settings.nVolume / 10;
	for (int i = 0; i < nSamples; i++)
	{
		float f = pSamples[i] * fScale;
		s16 s = (s16) (f > 32000.0f ? 32000.0f : f < -32000.0f ? -32000.0f : f);
		Buffer[2 * i] = Buffer[2 * i + 1] = s;
	}
	t->m_pSound->Write (Buffer, nSamples * 4);
}

// ---------------- keyboard ----------------

static u8 s_LastKeys[6];

static void PushKey (bool bDown, u8 ucUsage, u8 ucModifiers)
{
	unsigned n = (s_nKeyIn + 1) % 64;
	if (n == s_nKeyOut) return;
	s_Keys[s_nKeyIn] = { bDown, ucUsage, ucModifiers };
	DataMemBarrier ();
	s_nKeyIn = n;
}

static bool Contains (const u8 *p, u8 c)
{
	for (unsigned i = 0; i < 6; i++) if (p[i] == c) return true;
	return false;
}

void CKernel::KeyStatus (unsigned char ucModifiers, const unsigned char RawKeys[6])
{
	if (RawKeys[0] >= 1 && RawKeys[0] <= 3) return;		// too many keys: no information
	for (unsigned i = 0; i < 6; i++)
		if (s_LastKeys[i] >= 4 && !Contains (RawKeys, s_LastKeys[i])) PushKey (false, s_LastKeys[i], ucModifiers);
	for (unsigned i = 0; i < 6; i++)
		if (RawKeys[i] >= 4 && !Contains (s_LastKeys, RawKeys[i])) PushKey (true, RawKeys[i], ucModifiers);
	memcpy (s_LastKeys, RawKeys, 6);
}

void CKernel::KeyboardRemoved (CDevice *, void *)
{
	static const u8 None[6] = { 0 };
	s_pThis->m_pKeyboard = nullptr;
	KeyStatus (0, None);
}

void CKernel::UpdateKeyboard (void)
{
	m_USBHCI.UpdatePlugAndPlay ();
	if (m_pKeyboard) return;
	CUSBKeyboardDevice *p = (CUSBKeyboardDevice *) m_DeviceNameService.GetDevice ("ukbd1", FALSE);
	if (!p) return;
	m_pKeyboard = p;
	p->RegisterRemovedHandler (KeyboardRemoved);
	p->RegisterKeyStatusHandlerRaw (KeyStatus);
	m_Logger.Write (From, LogNotice, "keyboard found");
}

// The KC knows one key at a time. The newest one counts; if it is released
// while an older one is still held, that one comes back (cursor keys in games).
static struct { u8 ucUsage, ucCode; } s_Held[6];
static unsigned s_nHeld;

void CKernel::ReleaseKeys (void)
{
	if (s_nHeld) KcKey (s_Held[s_nHeld - 1].ucCode, false);
	s_nHeld = 0;
}

void CKernel::HandleKey (bool bDown, u8 ucUsage, u8 ucModifiers)
{
	bool bCtrl = ucModifiers & 0x11, bShift = ucModifiers & 0x22, bAltGr = ucModifiers & 0x40;
	if (!bDown)
	{
		for (unsigned i = 0; i < s_nHeld; i++)
		{
			if (s_Held[i].ucUsage != ucUsage) continue;
			bool bActive = i == s_nHeld - 1;
			u8 ucCode = s_Held[i].ucCode;
			for (unsigned k = i; k + 1 < s_nHeld; k++) s_Held[k] = s_Held[k + 1];
			s_nHeld--;
			if (bActive)
			{
				KcKey (ucCode, false);
				if (s_nHeld) KcKey (s_Held[s_nHeld - 1].ucCode, true);
			}
			break;
		}
		return;
	}

	unsigned nMenu = MenuKeyNone;
	switch (ucUsage)
	{
	case 0x44: nMenu = MenuKeyF11; break;
	case 0x45: nMenu = MenuKeyF12; break;
	case 0x29: if (bCtrl) nMenu = MenuKeyF11; break;	// Pi 400: no F11/F12
	case 0x2B: if (bCtrl) nMenu = MenuKeyF12; break;
	}
	if (nMenu == MenuKeyNone && MenuIsOpen ())
	{
		switch (ucUsage)
		{
		case 0x28: case 0x58: nMenu = MenuKeyEnter; break;
		case 0x29: nMenu = MenuKeyEsc; break;
		case 0x2A: nMenu = MenuKeyBack; break;
		case 0x4A: nMenu = MenuKeyHome; break;
		case 0x4B: nMenu = MenuKeyPageUp; break;
		case 0x4D: nMenu = MenuKeyEnd; break;
		case 0x4E: nMenu = MenuKeyPageDown; break;
		case 0x4F: nMenu = MenuKeyRight; break;
		case 0x50: nMenu = MenuKeyLeft; break;
		case 0x51: nMenu = MenuKeyDown; break;
		case 0x52: nMenu = MenuKeyUp; break;
		}
		if (nMenu == MenuKeyNone) return;
	}
	if (nMenu != MenuKeyNone)
	{
		ReleaseKeys ();
		MenuKey (nMenu);
		return;
	}

	u8 ucCode = KeymapToKC (ucUsage, bShift, bAltGr);
	if (ucCode == 0 || s_nHeld == 6) return;
	if (s_nHeld) KcKey (s_Held[s_nHeld - 1].ucCode, false);
	s_Held[s_nHeld].ucUsage = ucUsage;
	s_Held[s_nHeld++].ucCode = ucCode;
	KcKey (ucCode, true);
}

void CKernel::HandleKeys (void)
{
	static u8 s_ucRepeat, s_ucRepeatMods;
	static unsigned s_nRepeatAt;
	while (s_nKeyOut != s_nKeyIn)
	{
		TKeyEvent E = s_Keys[s_nKeyOut];
		DataMemBarrier ();
		s_nKeyOut = (s_nKeyOut + 1) % 64;
		HandleKey (E.bDown, E.ucUsage, E.ucModifiers);
		if (E.bDown) { s_ucRepeat = E.ucUsage; s_ucRepeatMods = E.ucModifiers; s_nRepeatAt = CTimer::GetClockTicks () + 400000; }
		else if (E.ucUsage == s_ucRepeat) s_ucRepeat = 0;
	}
	// cursor keys repeat in the menus (the KC repeats its keys itself)
	if (s_ucRepeat >= 0x4B && s_ucRepeat <= 0x52 && MenuIsOpen ()
	    && (int) (CTimer::GetClockTicks () - s_nRepeatAt) >= 0)
	{
		s_nRepeatAt = CTimer::GetClockTicks () + 50000;
		HandleKey (true, s_ucRepeat, s_ucRepeatMods);
	}
}

// ---------------- menu callbacks ----------------

static bool IsProgram (const char *pName)
{
	const char *pDot = nullptr;
	for (const char *p = pName; *p; p++) if (*p == '.') pDot = p;
	return pDot && (strcasecmp (pDot, ".kcc") == 0 || strcasecmp (pDot, ".tap") == 0);
}

unsigned CKernel::ListFiles (const char *pPath, TMenuFile *pFiles, unsigned nMax)
{
	CString Path;
	Path.Format (*pPath ? "SD:/programme/%s" : "SD:/programme", pPath);
	DIR Dir;
	FILINFO Info;
	unsigned n = 0;
	if (f_opendir (&Dir, Path) != FR_OK) return 0;
	while (n < nMax && f_readdir (&Dir, &Info) == FR_OK && Info.fname[0])
	{
		bool bDir = Info.fattrib & AM_DIR;
		if (Info.fname[0] == '.' || (Info.fattrib & (AM_HID | AM_SYS))) continue;
		if (strlen (Info.fname) >= MENU_NAME || (!bDir && !IsProgram (Info.fname))) continue;
		TMenuFile New;
		strcpy (New.Name, Info.fname);
		New.bDir = bDir;
		unsigned i = n++;			// folders first, then by name
		while (i > 0 && (pFiles[i-1].bDir != bDir ? bDir : strcasecmp (pFiles[i-1].Name, New.Name) > 0))
		{
			pFiles[i] = pFiles[i-1];
			i--;
		}
		pFiles[i] = New;
	}
	f_closedir (&Dir);
	return n;
}

bool CKernel::LoadProgram (const char *pPath, char *pText, unsigned nTextSize)
{
	static u8 Buffer[128 * 1024 + 4096];
	CString Path, Text;
	Path.Format ("SD:/programme/%s", pPath);
	memset (Buffer, 0, sizeof Buffer);
	int nSize = StorageLoad (Path, Buffer, 128 * 1024);
	bool bStarted = false;
	int nResult = KcLoadUnknown;

	// a KC85/4 program shows only garbage on the KC85/3; Enter again starts it anyway
	static CString Warned;
	if (   nSize > 0 && s_pThis->m_Settings.nModel == KcModel3 && KcIsFor85_4 (Buffer, nSize)
	    && strcmp (Warned, pPath) != 0)
	{
		Warned = pPath;
		strncpy (pText, MenuT ("F}r KC85/4: F11, System. Enter: trotzdem", "For KC85/4: F11, System. Enter: run anyway"), nTextSize - 1);
		pText[nTextSize - 1] = 0;
		return false;
	}
	Warned = "";
	if (nSize >= 0)
	{
		// a program that starts by itself gets a freshly switched-on KC;
		// other files (data, BASIC parts) go into the running one
		unsigned nHeader = nSize > 17 && Buffer[0] == 0xC3 && memcmp (Buffer + 1, "KC-TAPE", 7) == 0 ? 17 : 0;
		if (nSize > 160 && Buffer[nHeader + 16] == 3)
		{
			s_pThis->ReleaseKeys ();
			s_pThis->m_bMute = true;
			KcReset ();
			for (unsigned i = 0; i < BOOT_FRAMES; i++) KcRunFrame ();
			s_pThis->m_bMute = false;
		}
		nResult = KcLoad (Buffer, nSize, true, &bStarted);
	}
	s_pThis->m_Logger.Write (From, LogNotice, "load %s: size %d, result %d, started %d", pPath, nSize, nResult, bStarted);
	if (nResult == KcLoadOK && bStarted) return true;
	if (nSize < 0) Text = MenuT ("Datei nicht lesbar oder zu gro~.", "File cannot be read or is too big.");
	else if (nResult == KcLoadUnknown) Text = MenuT ("Kein KC85-Programm (KCC/TAP).", "Not a KC85 program (KCC/TAP).");
	else if (nResult == KcLoadBadAddress) Text = MenuT ("Ung}ltige Ladeadresse.", "Bad load address.");
	else Text = MenuT ("Geladen, startet nicht selbst.", "Loaded, does not start by itself.");
	strncpy (pText, Text, nTextSize - 1);
	pText[nTextSize - 1] = 0;
	return false;
}

void CKernel::ResetKC (void)
{
	s_pThis->ReleaseKeys ();
	KcReset ();
}

void CKernel::RestartPi (void)
{
	s_pThis->m_LogBuffer.Flush ();
	reboot ();
}

void CKernel::PowerOff (void)
{
	// Like Linux: a watchdog reset into the firmware's halt partition (63).
	// HDMI, USB and the processor are off then, only the power LED may stay on.
	s_pThis->m_Logger.Write (From, LogNotice, "power off");
	s_pThis->m_LogBuffer.Flush ();
	StorageClose ();
	s_pThis->m_ActLED.Off ();
	PeripheralEntry ();
	write32 (ARM_PM_RSTS, (read32 (ARM_PM_RSTS) & ARM_PM_RSTS_PART_CLEAR) | ARM_PM_PASSWD | 0x555);
	write32 (ARM_PM_WDOG, ARM_PM_PASSWD | 10);
	write32 (ARM_PM_RSTC, (read32 (ARM_PM_RSTC) & ARM_PM_RSTC_CLEAR) | ARM_PM_PASSWD | ARM_PM_RSTC_REBOOT);
	for (;;) asm volatile ("wfi");
}

void CKernel::Info (unsigned nInfo, char *pText, unsigned nTextSize)
{
	CString Text;
	CKernel *t = s_pThis;
	switch (nInfo)
	{
	case MenuInfoBoard:	  Text = CMachineInfo::Get ()->GetMachineName (); break;
	case MenuInfoClock:	  Text.Format ("%u MHz", t->m_CPUThrottle.GetClockRate () / 1000000); break;
	case MenuInfoTemperature: Text.Format (MenuT ("%u Grad", "%u degrees"), t->m_CPUThrottle.GetTemperature ()); break;
	case MenuInfoLoad:	  Text.Format (MenuT ("%u%% (ein Kern)", "%u%% (one core)"), t->m_nFrameTicks * 100 / KcFrameUs ()); break;
	case MenuInfoUSBSound:
		if (t->m_bUSBSound && t->m_pSound) Text.Format (MenuT ("spielt, %u Hz", "playing, %u Hz"), t->m_nSampleRate);
		else if (HasUSBSound ()) Text = t->m_bUSBFailed ? MenuT ("geht leider nicht", "does not work") : MenuT ("gefunden", "found");
#ifdef USB_SOUND
		else Text = MenuT ("nicht gefunden", "not found");
#else
		else Text = MenuT ("nur am Pi 4/400", "Pi 4/400 only");
#endif
		break;
	case MenuInfoMonitor:	  
		if (t->m_nRefreshUs)
		{
			unsigned n = (10000000 + t->m_nRefreshUs / 2) / t->m_nRefreshUs;
			Text.Format ("%ux%u, %u,%u Hz", t->m_nMonitorWidth, t->m_nMonitorHeight, n / 10, n % 10);
		}
		else Text.Format ("%ux%u", t->m_nMonitorWidth, t->m_nMonitorHeight);
		break;
	}
	strncpy (pText, Text, nTextSize - 1);
	pText[nTextSize - 1] = 0;
}

// ---------------- main loop ----------------

void CKernel::Run (void)
{
	static const TMenuHost Host = { ListFiles, LoadProgram, SaveSettings, ResetKC, RestartPi, PowerOff, HasUSBSound, Info };
	SetStartFont ();

	TStorageProgress *pProgress = [] (const char *pText) { s_pThis->Message ("Erster Start", pText); };
	if (!m_EMMC.Initialize () || !StorageInit (&m_EMMC, m_EMMC.GetSize (), pProgress))
	{
		Message ("Fehler", "Die SD-Karte l{~t sich nicht benutzen.\n\n"
			 "Bitte das Image neu schreiben oder\neine andere Karte versuchen.");
		return;
	}
	m_LogBuffer.EnableFile ();
	MeasureRefresh ();
	{
		static char Text[2048];
		int nSize = StorageMountBoot () ? StorageLoad (HDMI_FILE, Text, sizeof Text - 1) : -1;
		Text[nSize > 0 ? nSize : 0] = 0;
		HdmiParse (Text, &m_Hdmi);
		m_Settings.nResolution = m_Hdmi.nResolution;
		m_Settings.n60Hz = m_Hdmi.n60Hz;
	}
	if (!m_USBHCI.Initialize ()) m_Logger.Write (From, LogError, "USB does not start");
	CheckHdmi ();
	m_Settings.nResolution = m_Hdmi.nResolution;
	m_Settings.n60Hz = m_Hdmi.n60Hz;
	if (!LoadRoms ())
	{
		m_LogBuffer.Flush ();
		return;
	}
	LoadSettings ();
	MenuInit (&Host, &m_Settings, KC_VERSION);
	KcInit (m_nSampleRate, Audio);

	StartSound ();

	u64 nNext = CTimer::GetClockTicks64 (), nLast = nNext;
	unsigned nFrames = 0, nSum = 0, nMax = 0, nLate = 0;
	for (;;)
	{
		UpdateKeyboard ();
		HandleKeys ();
		UpdateUSBSound ();
		if (m_Settings.nShape != m_nShape && !InitScreen ())
		{
			m_Logger.Write (From, LogError, "no screen after change of shape");
			return;
		}

		if (MenuIsOpen ())
		{
			MenuDraw (s_MenuPicture, KcPicture ());
			ShowMenuPicture ();
		}
		else
		{
			unsigned t0 = CTimer::GetClockTicks ();
			KcRunFrame ();
			ShowKC ();
			unsigned t = CTimer::GetClockTicks () - t0;	// with the picture
			nSum += t;
			if (t > nMax) nMax = t;
			if (++nFrames % 50 == 0)
			{
				m_nFrameTicks = nSum / 50;
				if (nFrames == 250 || nFrames % 3000 == 0)
					m_Logger.Write (From, LogNotice, "KC frame %u us (max %u), late %u, %u C, %u MHz",
							m_nFrameTicks, nMax, nLate, m_CPUThrottle.GetTemperature (),
							m_CPUThrottle.GetClockRate () / 1000000);
				nSum = 0;
			}
		}
		m_CPUThrottle.Update ();
		m_LogBuffer.Flush ();

		// error of the sound queue in frames, 60 ms are wanted
		int nError = m_pSound && !MenuIsOpen ()
			   ? (int) m_pSound->GetQueueFramesAvail () - (int) m_nSampleRate * 60 / 1000 : 0;

		// 50 Hz monitor: it sets the pace, every KC picture is shown exactly
		// once. The KC makes a little more than 50, so the sound rate is
		// matched to the monitor, corrected by at most 0.5 %.
		u64 nNow = CTimer::GetClockTicks64 ();
		if (m_bVSync && nNow - nLast < 19000)
		{
			if (m_pFrameBuffer->WaitForVerticalSync ())
			{
				int nTrim = nError * 2;		// in 1/1000000
				if (nTrim > 5000) nTrim = 5000;
				if (nTrim < -5000) nTrim = -5000;
				KcSetSampleRate ((unsigned) ((u64) m_nSampleRate * m_nRefreshUs / KcFrameUs ()
							     * (unsigned) (1000000 - nTrim) / 1000000));
				nNow = CTimer::GetClockTicks64 ();
				while (nNow < nLast + 17000) nNow = CTimer::GetClockTicks64 ();	// never too fast
				nLast = nNext = nNow;
				continue;
			}
			m_Logger.Write (From, LogWarning, "no vsync, pace by the clock");
			m_bVSync = false;
			KcSetSampleRate (m_nSampleRate);
		}
		if (m_bVSync)				// this picture took too long: go on at once
		{
			nLast = nNext = nNow;
			continue;
		}

		// other monitors: 50 pictures per second by the clock, at most 1 %
		// faster or slower to keep the sound queue filled
		int nAdjust = nError / 16;
		if (nAdjust > 200) nAdjust = 200;
		if (nAdjust < -200) nAdjust = -200;
		nNext += KcFrameUs () + nAdjust;
		nNow = CTimer::GetClockTicks64 ();
		if (nNow > nNext + 100000) { nNext = nNow; nLate++; }	// was busy (loading, menu): no catching up
		while (CTimer::GetClockTicks64 () < nNext) asm volatile ("yield");
	}
}
