//
// menu.c
//
#include "menu.h"
#include "kccore.h"
#include "hdmimode.h"
#include "scale.h"
#include <string.h>

// palette of the KC85/4: 0..15 foreground, 16..23 background
#define PAPER	17		// dark blue, the colours CAOS starts with
#define INK	7		// white
#define SOFT	23		// light grey
#define ACCENT	6		// yellow

static uint8_t s_Font[256 * 8];
static const TMenuHost *s_pHost;
static TSettings *s_pSet;
static TSettings s_Saved;
static const char *s_pVersion = "";

static enum { Closed, Programs, Settings } s_Page;

static TMenuFile s_Files[MENU_MAX_FILES];
static unsigned s_nFiles, s_nSel, s_nTop;
static bool s_bResetTab;
static char s_Path[256];
static char s_Current[MENU_NAME];
static char s_Text[80];

static unsigned s_nArea, s_nRow;
static bool s_bRight;			// the options have the cursor
static unsigned s_nStartModule[2];	// what the running KC has
static unsigned s_nStartSound;
static unsigned s_nStartResolution, s_nStart60Hz;

static uint8_t *s_pBuf;

// ---------------- drawing ----------------

static void Box (int x, int y, int w, int h, uint8_t c)
{
	for (int i = y; i < y + h; i++)
		if (i >= 0 && i < MENU_HEIGHT) memset (s_pBuf + i * MENU_WIDTH + x, c, w);
}

static int Text (int x, int y, const char *p, uint8_t nInk)
{
	for (; *p && x + 8 <= MENU_WIDTH; p++, x += 8)
	{
		const uint8_t *g = s_Font + (uint8_t) *p * 8;
		for (int i = 0; i < 8; i++)
		{
			uint8_t *d = s_pBuf + (y + i) * MENU_WIDTH + x;
			for (int b = 0; b < 8; b++) if (g[i] & (0x80 >> b)) d[b] = nInk;
		}
	}
	return x;
}

static void TextRight (int x, int y, const char *p, uint8_t nInk)
{
	Text (x - (int) strlen (p) * 8, y, p, nInk);
}

static void Window (int x, int y, int w, int h)
{
	Box (x, y, w, h, INK);
	Box (x + 4, y + 2, w - 8, h - 4, PAPER);
}

static void Background (const uint8_t *pKC)
{
	for (int y = 0; y < MENU_HEIGHT; y++)
	{
		uint8_t *d = s_pBuf + y * MENU_WIDTH;
		if (!pKC) { memset (d, 0, MENU_WIDTH); continue; }
		const uint8_t *s = pKC + y * KC_FB_PITCH;
		for (int x = 0; x < KC_WIDTH; x++) d[2 * x] = d[2 * x + 1] = s[x] + MENU_DIM;
	}
}

static void Copy (char *pDest, const char *pSrc, unsigned nSize)
{
	unsigned i = 0;
	for (; pSrc[i] && i + 1 < nSize; i++) pDest[i] = pSrc[i];
	pDest[i] = 0;
}

// file names: characters the KC does not have become '-'
static void FileLabel (const TMenuFile *pFile, char *Out, unsigned nMax)
{
	unsigned n = 0;
	if (pFile->bDir) Out[n++] = '<';
	for (const char *p = pFile->Name; *p && n + 2 < nMax; p++)
	{
		uint8_t c = (uint8_t) *p;
		if ((c & 0xC0) == 0x80) continue;	// rest of a UTF-8 character
		Out[n++] = c < 0x20 || c > 0x7A || (c >= '[' && c <= '^') || c == '`' ? '-' : (char) c;
	}
	if (pFile->bDir) Out[n++] = '>';
	Out[n] = 0;
}

// ---------------- F12: programs ----------------

#define LIST_ROWS	13

static void ReadFolder (void)
{
	s_nFiles = 0;
	if (s_Path[0])
	{
		strcpy (s_Files[0].Name, "..");
		s_Files[0].bDir = true;
		s_nFiles = 1;
	}
	s_nFiles += s_pHost->pListFiles (s_Path, s_Files + s_nFiles, MENU_MAX_FILES - s_nFiles);
	s_nSel = s_nTop = 0;
}

static void FolderUp (void)
{
	char Old[MENU_NAME];
	char *pSlash = 0;
	for (char *p = s_Path; *p; p++) if (*p == '/') pSlash = p;
	Copy (Old, pSlash ? pSlash + 1 : s_Path, sizeof Old);
	if (pSlash) *pSlash = 0;
	else s_Path[0] = 0;
	ReadFolder ();
	for (unsigned i = 0; i < s_nFiles; i++)
		if (strcmp (s_Files[i].Name, Old) == 0) s_nSel = i;
}

static void KeyPrograms (unsigned nKey)
{
	s_Text[0] = 0;
	if (nKey == MenuKeyLeft || nKey == MenuKeyRight) { s_bResetTab = !s_bResetTab; return; }
	if (s_bResetTab)
	{
		if (nKey == MenuKeyEnter)
		{
			s_Page = Closed;
			s_Current[0] = 0;
			s_pHost->pResetKC ();
		}
		else if (nKey == MenuKeyDown) s_bResetTab = false;
		return;
	}
	unsigned nLast = s_nFiles ? s_nFiles - 1 : 0;
	switch (nKey)
	{
	case MenuKeyUp:		s_nSel = s_nSel ? s_nSel - 1 : nLast; break;
	case MenuKeyDown:	s_nSel = s_nSel < nLast ? s_nSel + 1 : 0; break;
	case MenuKeyPageUp:	s_nSel = s_nSel > LIST_ROWS ? s_nSel - LIST_ROWS : 0; break;
	case MenuKeyPageDown:	s_nSel = s_nSel + LIST_ROWS < nLast ? s_nSel + LIST_ROWS : nLast; break;
	case MenuKeyHome:	s_nSel = 0; break;
	case MenuKeyEnd:	s_nSel = nLast; break;
	case MenuKeyBack:	if (s_Path[0]) FolderUp (); break;
	case MenuKeyEnter:
		if (s_nFiles == 0) break;
		if (strcmp (s_Files[s_nSel].Name, "..") == 0) { FolderUp (); break; }
		{
			char Full[256];
			unsigned nLen = strlen (s_Path), nName = strlen (s_Files[s_nSel].Name);
			if (nLen + nName + 2 > sizeof Full) break;
			strcpy (Full, s_Path);
			if (nLen) strcat (Full, "/");
			strcat (Full, s_Files[s_nSel].Name);
			if (s_Files[s_nSel].bDir)
			{
				strcpy (s_Path, Full);
				ReadFolder ();
			}
			else if (s_pHost->pLoad (Full, s_Text, sizeof s_Text))
			{
				FileLabel (&s_Files[s_nSel], s_Current, sizeof s_Current);
				s_Page = Closed;
			}
		}
		break;
	}
	if (s_nSel < s_nTop) s_nTop = s_nSel;
	if (s_nSel >= s_nTop + LIST_ROWS) s_nTop = s_nSel - LIST_ROWS + 1;
}

static void DrawPrograms (void)
{
	const int X = 120, Y = 20, W = 400, H = 214;
	Window (X, Y, W, H);
	Box (s_bResetTab ? X + 104 : X + 12, Y + 7, s_bResetTab ? 56 : 88, 11, INK);
	Text (X + 20, Y + 9, "PROGRAMME", s_bResetTab ? SOFT : PAPER);
	Text (X + 112, Y + 9, "RESET", s_bResetTab ? PAPER : SOFT);
	char Folder[24];
	Copy (Folder, s_Path[0] ? s_Path : "programme", sizeof Folder);
	TextRight (X + W - 16, Y + 9, Folder, SOFT);

	Text (X + 16, Y + 25, s_bResetTab ? "KC aus- und wieder einschalten"
			    : s_Current[0] ? s_Current : "kein Programm geladen", INK);
	Box (X + 16, Y + 36, W - 32, 1, ACCENT);

	for (unsigned i = 0; i < LIST_ROWS && s_nTop + i < s_nFiles; i++)
	{
		char Label[46];
		bool bSel = s_nTop + i == s_nSel && !s_bResetTab;
		int y = Y + 41 + i * 11;
		FileLabel (&s_Files[s_nTop + i], Label, sizeof Label);
		if (bSel) Box (X + 12, y - 1, W - 24, 11, INK);
		Text (X + 16, y + 1, Label, bSel ? PAPER : INK);
	}
	if (s_nFiles == 0)
	{
		static const char *const Help[] = { "Der Ordner ist leer.", "", "Dateien .KCC und .TAP am PC oder Mac",
						    "auf die SD-Karte kopieren:", "Laufwerk KC85, Ordner programme" };
		for (unsigned i = 0; i < 5; i++) Text (X + 16, Y + 46 + i * 11, Help[i], SOFT);
	}
	if (s_nTop > 0) Text (X + W - 20, Y + 26, "\x0B", ACCENT);
	if (s_nTop + LIST_ROWS < s_nFiles) Text (X + W - 20, Y + 187, "\x0A", ACCENT);

	Box (X + 16, Y + 196, W - 32, 1, SOFT);
	if (s_Text[0]) Text (X + 16, Y + 187, s_Text, ACCENT);
	Text (X + 16, Y + 201, "\x08\x09 Reiter  Enter  R}cktaste hoch  Esc zu", SOFT);
}

// ---------------- F11: settings ----------------

enum { AreaSystem, AreaModules, AreaPicture, AreaSound, AreaCount,
       ActSave = AreaCount, ActDefaults, ActRestart, ActPowerOff, ActClose, ActHelp, LeftCount };

static const char *const s_Left[LeftCount] =
{
	"System", "Module", "Bild", "Ton",
	"Speichern", "Standard", "Neustart", "Ausschalten", "Schlie~en", "Hilfe"
};

static unsigned Rows (void)
{
	switch (s_nArea)
	{
	case AreaSystem:  return 2;
	case AreaModules: return 2;
	case AreaPicture: return 5;
	case AreaSound:	  return 2;
	default:	  return 0;
	}
}

static bool Changed (void)
{
	return memcmp (&s_Saved, s_pSet, sizeof s_Saved) != 0;
}

static void ApplyModules (void)
{
	KcSetModule (0, s_pSet->nModule[0]);
	KcSetModule (1, s_pSet->nModule[1]);
}

static void ChangeValue (int nStep)
{
	if (s_nArea == AreaModules)
	{
		unsigned m = s_pSet->nModule[s_nRow];
		do m = (m + KcModCount + nStep) % KcModCount; while (!KcModuleAvailable (m));
		s_pSet->nModule[s_nRow] = m;
		ApplyModules ();
	}
	else if (s_nArea == AreaSystem)
	{
		unsigned nOther = s_pSet->nModel == KcModel4 ? KcModel3 : KcModel4;
		if (s_nRow != 0 || !KcModelAvailable (nOther)) return;
		s_pSet->nModel = nOther;
		KcSetModel (nOther);
	}
	else if (s_nArea == AreaPicture)
	{
		if (s_nRow == 0) s_pSet->nResolution = (s_pSet->nResolution + HdmiCount () + nStep) % HdmiCount ();
		else if (s_nRow == 1) { if (s_pSet->nResolution != HDMI_AUTO) s_pSet->n60Hz ^= 1; }
		else if (s_nRow == 2) s_pSet->nShape = (s_pSet->nShape + ShapeCount + nStep) % ShapeCount;
		else if (s_nRow == 4)
		{
			if (KcModel () == KcModel3) return;
			s_pSet->nLine85_3 ^= 1;
			KcSetLine85_3 (s_pSet->nLine85_3);
		}
		else s_pSet->nScanlines = (s_pSet->nScanlines + MenuScanCount + nStep) % MenuScanCount;
		if (s_pSet->nResolution == HDMI_AUTO) s_pSet->n60Hz = 0;
	}
	else if (s_nArea == AreaSound && s_nRow == 0)
	{
		// USB only while a sound card is plugged in
		do s_pSet->nSound = (s_pSet->nSound + MenuSoundCount + nStep) % MenuSoundCount;
		while (s_pSet->nSound == MenuSoundUSB && !s_pHost->pHasUSBSound ());
	}
	else if (s_nArea == AreaSound)
	{
		if (nStep < 0 && s_pSet->nVolume > 0) s_pSet->nVolume--;
		if (nStep > 0 && s_pSet->nVolume < 10) s_pSet->nVolume++;
	}
}

static void ResetFromMenu (void)
{
	s_nStartModule[0] = s_pSet->nModule[0];
	s_nStartModule[1] = s_pSet->nModule[1];
	s_Current[0] = 0;
	s_Page = Closed;
	s_pHost->pResetKC ();
}

static void KeySettings (unsigned nKey)
{
	s_Text[0] = 0;
	if (s_bRight)
	{
		unsigned n = Rows ();
		switch (nKey)
		{
		case MenuKeyUp:		s_nRow = (s_nRow + n - 1) % n; break;
		case MenuKeyDown:	s_nRow = (s_nRow + 1) % n; break;
		case MenuKeyHome:	s_nRow = 0; break;
		case MenuKeyEnd:	s_nRow = n - 1; break;
		case MenuKeyLeft:	ChangeValue (-1); break;
		case MenuKeyRight:	ChangeValue (1); break;
		case MenuKeyBack:	s_bRight = false; break;
		case MenuKeyEnter:
			if (s_nArea == AreaSystem && s_nRow == 1) ResetFromMenu ();
			else ChangeValue (1);
			break;
		}
		return;
	}
	switch (nKey)
	{
	case MenuKeyUp:		s_nArea = (s_nArea + LeftCount - 1) % LeftCount; break;
	case MenuKeyDown:	s_nArea = (s_nArea + 1) % LeftCount; break;
	case MenuKeyHome:	s_nArea = 0; break;
	case MenuKeyEnd:	s_nArea = LeftCount - 1; break;
	case MenuKeyBack:	s_Page = Closed; break;
	case MenuKeyRight:	if (Rows ()) { s_bRight = true; s_nRow = 0; } break;
	case MenuKeyEnter:
		if (Rows ()) { s_bRight = true; s_nRow = 0; break; }
		switch (s_nArea)
		{
		case ActSave:
			if (s_pHost->pSave ())
			{
				s_Saved = *s_pSet;
				Copy (s_Text, "Gespeichert.", sizeof s_Text);
			}
			else Copy (s_Text, "Speichern ging nicht!", sizeof s_Text);
			break;
		case ActDefaults:
			MenuDefaults (s_pSet);
			if (!KcModelAvailable (s_pSet->nModel)) s_pSet->nModel = KcModel ();
			KcSetModel (s_pSet->nModel);
			KcSetLine85_3 (s_pSet->nLine85_3);
			ApplyModules ();
			Copy (s_Text, "Grundeinstellung geladen, noch nicht gespeichert.", sizeof s_Text);
			break;
		case ActRestart:	s_pHost->pRestartPi (); break;
		case ActPowerOff:	s_pHost->pPowerOff (); break;
		case ActClose:		s_Page = Closed; break;
		}
		break;
	}
}

static const int WX = 32, WY = 10, WW = 576, WH = 236;
#define RIGHT_X		(WX + 144)
#define ROW_Y(n)	(WY + 30 + (int) (n) * 12)

static void Option (unsigned nRow, const char *pName, const char *pValue)
{
	bool bSel = s_bRight && s_nRow == nRow;
	int y = ROW_Y (nRow);
	if (bSel) Box (RIGHT_X - 4, y - 2, WX + WW - 12 - RIGHT_X + 4, 12, INK);
	Text (RIGHT_X, y, pName, bSel ? PAPER : SOFT);
	if (!pValue) return;
	int x = Text (RIGHT_X + 136, y, "< ", bSel ? PAPER : INK);
	x = Text (x, y, pValue, bSel ? PAPER : INK);
	Text (x, y, " >", bSel ? PAPER : INK);
}

static void Info (unsigned nRow, const char *pName, unsigned nInfo)
{
	char Value[48] = "";
	s_pHost->pInfo (nInfo, Value, sizeof Value);
	Text (RIGHT_X, ROW_Y (nRow), pName, SOFT);
	Text (RIGHT_X + 152, ROW_Y (nRow), Value, INK);
}

static void Note (unsigned nRow, const char *pText, uint8_t nInk)
{
	Text (RIGHT_X, ROW_Y (nRow), pText, nInk);
}

static void DrawHelp (void)
{
	static const char *const Keys[][2] =
	{
		{ "F11  Strg+Esc", "Einstellungen" },
		{ "F12  Strg+Tab", "Programme" },
		{ "Esc", "BRK" },
		{ "Umschalt+Esc", "STOP" },
		{ "F1 bis F6", "F1 bis F6, mit Umschalt F7-FC" },
		{ "Entf", "DEL" },
		{ "R}cktaste", "CLR" },
		{ "Einfg", "INS" },
		{ "Pos1", "HOME" },
		{ "Umschalt+Pos1", "Bild l|schen (CLS)" },
		{ "Feststelltaste", "SHIFT LOCK" },
		{ "Umschalt+A...", "kleine Buchstaben (wie am KC)" },
	};
	for (unsigned i = 0; i < sizeof Keys / sizeof Keys[0]; i++)
	{
		Text (RIGHT_X, ROW_Y (i), Keys[i][0], INK);
		Text (RIGHT_X + 136, ROW_Y (i), Keys[i][1], SOFT);
	}
}

static void DrawSettings (void)
{
	static const char *const Sound[MenuSoundCount] = { "automatisch", "Klinke", "HDMI", "USB", "aus" };
	static const char *const Shape[ShapeCount] = { "automatisch", "5:4", "4:3", "16:10", "16:9", "ohne Korrektur" };
	static const char *const Scan[MenuScanCount] = { "aus", "leicht", "stark" };
	Window (WX, WY, WW, WH);
	Text (WX + 16, WY + 9, KcModel () == KcModel3 ? "KC85/3 Einstellungen" : "KC85/4 Einstellungen", INK);
	TextRight (WX + WW - 16, WY + 9, s_pVersion, SOFT);
	Box (WX + 16, WY + 21, WW - 32, 1, ACCENT);
	Box (RIGHT_X - 10, WY + 26, 2, 180, SOFT);
	Box (WX + 16, WY + 211, WW - 32, 1, SOFT);

	for (unsigned i = 0; i < LeftCount; i++)
	{
		int y = ROW_Y (i + (i >= AreaCount));		// a gap before the actions
		bool bSel = i == s_nArea;
		if (bSel) Box (WX + 12, y - 2, 116, 12, s_bRight ? SOFT : INK);
		Text (WX + 16, y, s_Left[i], bSel ? PAPER : i < AreaCount ? INK : SOFT);
		if (i == ActSave && Changed ()) Text (WX + 16 + 10 * 8, y, "*", bSel ? PAPER : ACCENT);
	}

	switch (s_nArea)
	{
	case AreaSystem:
		{
			bool b3 = KcModel () == KcModel3;
			Option (0, "Rechner", s_pSet->nModel == KcModel3 ? "KC85/3" : "KC85/4");
			Option (1, "KC aus- und wieder einschalten (RESET)", 0);
			Text (RIGHT_X, ROW_Y (3), "L{uft gerade", SOFT);
			Text (RIGHT_X + 152, ROW_Y (3), b3 ? "KC85/3, 16 KB RAM, 1,75 MHz" : "KC85/4, 64 KB RAM, 1,77 MHz", INK);
			Text (RIGHT_X, ROW_Y (4), "Betriebssystem", SOFT);
			Text (RIGHT_X + 152, ROW_Y (4), b3 ? "CAOS 3.1 mit HC-BASIC" : "CAOS 4.2 mit HC-BASIC", INK);
			Info (6, "Raspberry Pi", MenuInfoBoard);
			Info (7, "Pi-Takt", MenuInfoClock);
			Info (8, "Temperatur", MenuInfoTemperature);
			Info (9, "Auslastung", MenuInfoLoad);
			if (s_pSet->nModel != KcModel ()) Note (11, "Der neue Rechner startet mit RESET.", ACCENT);
			else if (!KcModelAvailable (b3 ? KcModel4 : KcModel3))
			{
				Note (11, b3 ? "F}r den KC85/4 fehlen ROMs:" : "F}r den KC85/3 fehlt ein ROM:", SOFT);
				Note (12, b3 ? "caos42_c000.bin, caos42_e000.bin" : "caos31_e000.bin", SOFT);
			}
		}
		break;
	case AreaModules:
		Option (0, "Schacht 08", KcModuleName (s_pSet->nModule[0]));
		Option (1, "Schacht 0C", KcModuleName (s_pSet->nModule[1]));
		Note (4, "ROM-Module im CAOS einschalten und", SOFT);
		Note (5, "danach das Men} neu zeigen, z. B.:", SOFT);
		{
			// on the KC85/3 the built-in BASIC is in the way of the module
			unsigned r = 7;
			if (KcModel () == KcModel3) Note (r++, "%SWITCH 02 00", INK);
			Note (r++, s_pSet->nModule[0] >= KcModM026 ? "%SWITCH 08 C1" : "%SWITCH 0C C1", INK);
			Note (r, "%MENU", INK);
		}
		if (s_pSet->nModule[0] != s_nStartModule[0] || s_pSet->nModule[1] != s_nStartModule[1])
			Note (11, "Gilt nach RESET (System oder F12).", ACCENT);
		break;
	case AreaPicture:
		Option (0, "Aufl|sung", HdmiName (s_pSet->nResolution));
		Option (1, "Bildrate", s_pSet->nResolution == HDMI_AUTO ? "wie Monitor" : s_pSet->n60Hz ? "60 Hz" : "50 Hz");
		Option (2, "Monitorform", Shape[s_pSet->nShape % ShapeCount]);
		Option (3, "Scanlines", Scan[s_pSet->nScanlines % MenuScanCount]);
		Option (4, "Bildtakt", KcModel () == KcModel3 ? "KC85/3 (fest)" : s_pSet->nLine85_3 ? "wie KC85/3" : "KC85/4");
		Info (6, "L{uft gerade", MenuInfoMonitor);
		Note (8, "Mit 50 Hz laufen Bewegungen glatt.", SOFT);
		Note (9, "Bildtakt: Streifen in Digger u. a.", SOFT);
		if (s_pSet->nResolution != s_nStartResolution || s_pSet->n60Hz != s_nStart60Hz)
		{
			Note (11, "Speichern, dann Neustart. Danach das", ACCENT);
			Note (12, "neue Bild mit Enter best{tigen, sonst", ACCENT);
			Note (13, "kommt das alte von selbst zur}ck.", ACCENT);
		}
		break;
	case AreaSound:
		{
			char Volume[8] = "100%";
			if (s_pSet->nVolume < 10)
			{
				unsigned n = 0;
				if (s_pSet->nVolume) Volume[n++] = '0' + s_pSet->nVolume;
				Volume[n++] = '0'; Volume[n++] = '%'; Volume[n] = 0;
			}
			Option (0, "Tonausgabe", Sound[s_pSet->nSound % MenuSoundCount]);
			Option (1, "Lautst{rke", Volume);
			Info (3, "USB-Soundkarte", MenuInfoUSBSound);
			if (s_pSet->nSound != s_nStartSound)
				Note (11, "Speichern, dann Neustart.", ACCENT);
		}
		break;
	case ActSave:	  Note (0, "Einstellungen auf die Karte schreiben", SOFT); break;
	case ActDefaults: Note (0, "Auslieferungszustand laden", SOFT); break;
	case ActRestart:  Note (0, "Raspberry Pi neu starten", SOFT);
			  Note (1, "Nicht Gespeichertes geht verloren.", SOFT); break;
	case ActPowerOff: Note (0, "Raspberry Pi ausschalten", SOFT);
			  Note (1, "Nicht Gespeichertes geht verloren.", SOFT);
			  Note (3, "Wieder einschalten: Strom kurz trennen,", SOFT);
			  Note (4, "am Pi 400 mit Fn+F10.", SOFT); break;
	case ActClose:	  Note (0, "Zur}ck zum KC", SOFT); break;
	case ActHelp:	  DrawHelp (); break;
	}
	if (s_Text[0]) Note (3, s_Text, ACCENT);
	Text (WX + 16, WY + 217, s_bRight ? "\x08\x09 Wert  \x0B\x0A Zeile  Enter  Esc zur}ck"
					  : "\x0B\x0A Bereich  \x09 oder Enter hinein  Esc schlie~en", SOFT);
}

// ---------------- interface ----------------

void MenuDefaults (TSettings *pSettings)
{
	memset (pSettings, 0, sizeof *pSettings);
	pSettings->nVolume = 7;
}

void MenuSetFont (const uint8_t *pFont)
{
	memcpy (s_Font, pFont, sizeof s_Font);
}

void MenuFontFromCaos (const uint8_t *pCaosE)
{
	for (unsigned i = 0; i < 0x40 * 8; i++) s_Font[0x20 * 8 + i] = pCaosE[0x0E00 + i];	// EE00: 20..5F
	for (unsigned i = 0; i < 0x20 * 8; i++) s_Font[i] = pCaosE[0x1E00 + i];			// FE00: 00..1F
	for (unsigned i = 0; i < 0x20 * 8; i++) s_Font[0x60 * 8 + i] = pCaosE[0x1F00 + i];	// FF00: 60..7F
}

void MenuInit (const TMenuHost *pHost, TSettings *pSettings, const char *pVersion)
{
	s_pHost = pHost;
	s_pSet = pSettings;
	s_Saved = *pSettings;
	s_pVersion = pVersion;
	s_nStartModule[0] = pSettings->nModule[0];
	s_nStartModule[1] = pSettings->nModule[1];
	s_nStartSound = pSettings->nSound;
	s_nStartResolution = pSettings->nResolution;
	s_nStart60Hz = pSettings->n60Hz;
}

bool MenuIsOpen (void)
{
	return s_Page != Closed;
}

void MenuKey (unsigned nKey)
{
	if (nKey == MenuKeyF12 || nKey == MenuKeyF11)
	{
		s_Text[0] = 0;
		int nPage = nKey == MenuKeyF12 ? Programs : Settings;
		if ((int) s_Page == nPage) { s_Page = Closed; return; }
		if (nPage == Programs)
		{
			// the folder may have changed, but stay on the same entry
			unsigned nOld = s_nSel, nTop = s_nTop;
			ReadFolder ();
			if (nOld < s_nFiles) { s_nSel = nOld; s_nTop = nTop; }
			s_bResetTab = false;
		}
		s_bRight = false;
		s_Page = nPage;
		return;
	}
	if (s_Page == Closed) return;
	if (nKey == MenuKeyEsc)
	{
		if (s_Page == Settings && s_bRight) s_bRight = false;
		else s_Page = Closed;
		s_Text[0] = 0;
		return;
	}
	if (s_Page == Programs) KeyPrograms (nKey);
	else KeySettings (nKey);
}

void MenuDraw (uint8_t *pBuffer, const uint8_t *pKC)
{
	s_pBuf = pBuffer;
	Background (pKC);
	if (s_Page == Programs) DrawPrograms ();
	else if (s_Page == Settings) DrawSettings ();
}

void MenuDrawMessage (uint8_t *pBuffer, const char *pTitle, const char *pText)
{
	const int X = 120, Y = 32, W = 400, H = 188;
	s_pBuf = pBuffer;
	Background (0);
	Window (X, Y, W, H);
	Text (X + 16, Y + 10, pTitle, INK);
	Box (X + 16, Y + 22, W - 32, 1, ACCENT);
	char Line[48];
	int y = Y + 34;
	while (*pText)
	{
		unsigned n = 0;
		for (; *pText && *pText != '\n'; pText++) if (n + 1 < sizeof Line) Line[n++] = *pText;
		Line[n] = 0;
		Text (X + 16, y, Line, SOFT);
		y += 12;
		if (*pText) pText++;
	}
}
