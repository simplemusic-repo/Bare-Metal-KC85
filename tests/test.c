// Runs the KC85/4, the key map and the menus on a PC and saves pictures.
//   tests/run.sh [folder for pictures]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "kccore.h"
#include "menu.h"
#include "keymap.h"
#include "hdmimode.h"
#include "scale.h"

static uint8_t s_Buf[MENU_WIDTH * MENU_HEIGHT];
static int s_nBad;
static long s_nSamples, s_nCross;
static float s_fMax;
static const char *s_pOut = ".";
static TSettings s_Set = { { 0, 0 }, 0, 7, 0, 0, 0, 0, 0, 0 };

static void Check (const char *pWhat, int bOK)
{
	printf ("%-52s %s\n", pWhat, bOK ? "ok" : "FEHLER");
	if (!bOK) s_nBad++;
}
static void Audio (const float *p, int n)
{
	static float fLast;
	for (int i = 0; i < n; i++)
	{
		if ((p[i] > 0) != (fLast > 0)) s_nCross++;
		fLast = p[i];
		if (fabsf (p[i]) > s_fMax) s_fMax = fabsf (p[i]);
	}
	s_nSamples += n;
}
static void Shot (const char *pName, const uint8_t *b)
{
	char Path[300];
	snprintf (Path, sizeof Path, "%s/%s.ppm", s_pOut, pName);
	FILE *f = fopen (Path, "wb");
	fprintf (f, "P6 320 256 255\n");
	for (int y = 0; y < 256; y++) for (int x = 0; x < 320; x++)
	{
		uint32_t c = KcPalette ()[b[y * 512 + x]];
		fputc (c, f); fputc (c >> 8, f); fputc (c >> 16, f);
	}
	fclose (f);
}
static void MenuShot (const char *pName)
{
	char Path[300];
	snprintf (Path, sizeof Path, "%s/%s.ppm", s_pOut, pName);
	FILE *f = fopen (Path, "wb");
	fprintf (f, "P6 640 512 255\n");
	for (int y = 0; y < 512; y++) for (int x = 0; x < 640; x++)
	{
		uint8_t i = s_Buf[y / 2 * 640 + x];
		uint32_t c = KcPalette ()[i & 63];
		if (i & MENU_DIM) c = c >> 1 & 0x7F7F7F;
		fputc (c, f); fputc (c >> 8, f); fputc (c >> 16, f);
	}
	fclose (f);
}
static void Run (int n) { while (n--) KcRunFrame (); }
static void Type (const char *p)
{
	for (; *p; p++) { int c = *p == '\n' ? 13 : *p; KcKey (c, true); Run (4); KcKey (c, false); Run (c == 13 ? 25 : 4); }
}
// text in the CAOS screen buffer (B200, 40 columns)
static int OnScreen (const char *p)
{
	size_t n = strlen (p);
	for (unsigned a = 0xB200; a + n <= 0xB700; a++)
	{
		size_t i = 0;
		while (i < n && KcPeek (a + i) == (uint8_t) p[i]) i++;
		if (i == n) return 1;
	}
	return 0;
}
static unsigned List (const char *pPath, TMenuFile *f, unsigned nMax)
{
	unsigned n = pPath[0] ? 3 : 60;
	for (unsigned i = 0; i < n && i < nMax; i++)
	{
		f[i].bDir = !pPath[0] && i < 2;
		snprintf (f[i].Name, sizeof f[i].Name, f[i].bDir ? "SPIELE%u" : "PROGRAMM%02u.KCC", i);
	}
	return n;
}
static char s_Loaded[256];
static bool Load (const char *p, char *t, unsigned n) { strcpy (s_Loaded, p); (void) t; (void) n; return true; }
static int s_nSaved, s_nReset;
static bool Save (void) { s_nSaved++; return true; }
static void Reset (void) { s_nReset++; KcReset (); }
static void Nothing (void) {}
static bool s_bUSB;
static bool HasUSB (void) { return s_bUSB; }
static void Info (unsigned i, char *t, unsigned n)
{
	static const char *const T[] = { "Pi 3 Model B", "1200 MHz", "48 Grad", "41%", "1920x1080, 50,0 Hz", "gefunden" };
	snprintf (t, n, "%s", T[i]);
}

int main (int argc, char **argv)
{
	static uint8_t Rom[KcRomCount][8192];
	if (argc > 2) s_pOut = argv[2];
	for (int r = 0; r < KcRomCount; r++)
	{
		char Path[300];
		snprintf (Path, sizeof Path, "%s/%s", argv[1], KcRomInfo (r)->pName);
		FILE *f = fopen (Path, "rb");
		if (!f) { perror (Path); return 1; }
		size_t n = fread (Rom[r], 1, sizeof Rom[r], f);
		fclose (f);
		Check (KcRomInfo (r)->pName, KcFindRom (Rom[r], n) == r);
		KcSetRom (r, Rom[r], n);
	}
	Check ("Fremdes ROM wird nicht erkannt", KcFindRom (Rom[0], 4095) < 0 && KcFindRom (s_Buf, 8192) < 0);
	Check ("Start", KcInit (48000, Audio));
	int nBoot = 0;
	while (nBoot < 500 && !OnScreen ("V24DUP")) { Run (1); nBoot++; }
	printf ("CAOS-Menue nach %d Bildern\n", nBoot);
	Check ("CAOS-Menue erscheint", OnScreen ("KC-CAOS 4.2") && OnScreen ("V24DUP"));
	Run (50); Shot ("1_caos", KcPicture ());
	Type ("BASIC\n"); Run (100); Type ("\n"); Run (250);
	Check ("BASIC meldet sich", OnScreen ("BYTES FREE"));
	Type ("10 PRINT \"HALLO KC\"\n20 GOTO 10\n"); Type ("RUN\n"); Run (50);
	Check ("BASIC-Programm laeuft", OnScreen ("HALLO KC"));
	KcKey (3, true); Run (30); KcKey (3, false); Run (30);
	Check ("BRK haelt an", OnScreen ("BREAK IN"));
	s_nCross = 0; s_fMax = 0; s_nSamples = 0;
	Type ("SOUND 34,1,34,1,20,0\n");
	long n0 = s_nSamples; Run (50); (void) n0;
	printf ("Ton: max %.3f, %ld Nulldurchgaenge\n", s_fMax, s_nCross);
	Check ("SOUND macht Ton", s_fMax > 0.02f && s_nCross > 100);
	s_nSamples = 0; Run (500);
	double fRate = s_nSamples / (500 * KcFrameUs () / 1e6);
	printf ("Abtastrate %.0f\n", fRate);
	Check ("Abtastrate stimmt auf 1 %", fabs (fRate - 48000) < 480);

	KcSetSampleRate (44100); s_nSamples = 0; Run (500);
	fRate = s_nSamples / (500 * KcFrameUs () / 1e6);
	Check ("Abtastrate 44100", fabs (fRate - 44100) < 441); KcSetSampleRate (48000);

	// line length of the KC85/4 and the KC85/3
	{
		Check ("Bildtakt KC85/4: 50,1 Hz", KcFrameUs () > 19900 && KcFrameUs () < 19990);
		KcSetLine85_3 (true); Run (3);
		Check ("Bildtakt wie KC85/3: 50,6 Hz", KcFrameUs () > 19720 && KcFrameUs () < 19820);
		s_nSamples = 0; Run (500);
		Check ("Abtastrate auch mit KC85/3-Takt", fabs (s_nSamples / (500 * KcFrameUs () / 1e6) - 48000) < 480);
		KcSetLine85_3 (false); Run (3);
	}

	// KCC and TAP: LD A,'K' / CALL F003 (24h) ... writes a character and returns
	uint8_t Kcc[128 + 128 + 4096] = { 0 }, Tap[17 + 128 + 129 + 4096] = { 0 };
	static const uint8_t Code[] = { 0x3E, 'Q', 0xCD, 0x03, 0xF0, 0x24, 0x18, 0xF9 };
	memcpy (Kcc, "TEST       KCC", 14);
	Kcc[16] = 3; Kcc[18] = 0x02; Kcc[20] = 0x02; Kcc[19] = 0x80; Kcc[22] = 0x02;
	memcpy (Kcc + 128, Code, sizeof Code);
	bool bStarted;
	KcReset (); Run (nBoot + 50);
	Check ("KCC laden", KcLoad (Kcc, 256, true, &bStarted) == KcLoadOK && bStarted);
	Run (30); Check ("KCC laeuft", OnScreen ("QQQQQQQQ"));
	memcpy (Tap, "\xC3KC-TAPE by AF. \x01", 17); memcpy (Tap + 17, Kcc, 128); Tap[145] = 1; memcpy (Tap + 146, Kcc + 128, 128);
	KcReset (); Run (nBoot + 50);
	Check ("TAP laden", KcLoad (Tap, 274, true, &bStarted) == KcLoadOK && bStarted);
	Run (30); Check ("TAP laeuft", OnScreen ("QQQQQQQQ"));
	Check ("Muell wird abgelehnt", KcLoad (Rom[1] + 100, 1000, true, &bStarted) != KcLoadOK);
	Check ("Leere Datei wird abgelehnt", KcLoad (Kcc, 0, true, &bStarted) != KcLoadOK);
	Kcc[19] = 0xFF; Kcc[20] = 0xFF;
	static uint8_t Big[70000]; memcpy (Big, Kcc, 256);
	Check ("Endadresse FFFF wird abgelehnt", KcLoad (Big, 66000, true, &bStarted) == KcLoadBadAddress);

	// KC85/3: CAOS 3.1, BASIC, sound, programs, and back again
	KcSetModel (KcModel3);
	Check ("KC85/3 erst nach Reset", KcModel () == KcModel4);
	KcReset (); Check ("KC85/3 eingeschaltet", KcModel () == KcModel3);
	{
		int n3 = 0;
		while (n3 < 500 && !OnScreen ("MODIFY")) { Run (1); n3++; }
		printf ("CAOS 3.1 nach %d Bildern\n", n3);
		Check ("CAOS 3.1 erscheint", OnScreen ("CAOS 3.1"));
		Run (60); Shot ("k1_caos31", KcPicture ());
		Type ("BASIC\n"); Run (100); Type ("\n"); Run (250);
		Check ("KC85/3 BASIC", OnScreen ("BYTES FREE"));
		s_fMax = 0; s_nCross = 0; Type ("SOUND 34,1,34,1,20,0\n"); Run (20);
		printf ("KC85/3 Ton max %.3f\n", s_fMax);
		Check ("KC85/3 Ton", s_fMax > 0.02f && s_nCross > 100);
		float fLoud = s_fMax;
		Type ("SOUND 34,1,34,1,3,0\n"); s_fMax = 0; Run (20); printf ("KC85/3 leiser %.3f\n", s_fMax);
		Check ("KC85/3 Lautstaerke", s_fMax > 0.005f && s_fMax < fLoud / 3);
		Shot ("k2_basic", KcPicture ());
		KcReset (); Run (330);
		Kcc[19] = 0x80; Kcc[20] = 0x02;
		Check ("KC85/3 KCC laden", KcLoad (Kcc, 256, true, &bStarted) == KcLoadOK && bStarted);
		Run (60); Check ("KC85/3 KCC laeuft", OnScreen ("QQQQQQQQ"));
		Check ("KC85/3 Bildtakt", KcFrameUs () > 19900 && KcFrameUs () < 19990);
		KcSetModule (1, KcModM027); KcReset (); Run (330);
		Type ("SWITCH 02 00\n"); Run (40); Type ("SWITCH 0C C1\n"); Run (40); Type ("MENU\n"); Run (400); Shot ("k3_edas", KcPicture ());
		Check ("KC85/3 mit M027", OnScreen ("EDAS"));
		KcSetModule (1, 0); KcSetModel (KcModel4); KcReset (); Run (nBoot + 50);
		Check ("zurueck zum KC85/4", KcModel () == KcModel4 && OnScreen ("CAOS 4.2"));
	}

	// programs for the KC85/4 are recognized
	{
		uint8_t P[300] = { 0 };
		for (int i = 0; i < 3; i++)
		{
			Check ("zu wenig Hinweise auf KC85/4", !KcIsFor85_4 (P, sizeof P));
			P[150 + i * 10] = 0xD3; P[151 + i * 10] = i == 1 ? 0x86 : 0x84;
		}
		Check ("Programm fuer KC85/4 erkannt", KcIsFor85_4 (P, sizeof P) && !KcIsFor85_4 (P, 0) && !KcIsFor85_4 (Kcc, 256));
	}

	// modules
	KcSetModule (0, KcModM022); KcSetModule (1, KcModM027); KcReset (); Run (nBoot + 50);
	Type ("MODUL\n"); Run (60); Shot ("2_modul", KcPicture ());
	Check ("CAOS sieht M022 (F4) und M027 (FB)", OnScreen ("F4") && OnScreen ("FB"));
	Type ("SWITCH 0C C1\nMENU\n"); Run (60); Shot ("3_edas", KcPicture ());
	Check ("M027: EDAS im Menue", OnScreen ("EDAS"));
	KcSetModule (0, 0); KcSetModule (1, 0); KcReset (); Run (nBoot + 50);

	// key map
	Check ("Tasten: y/z, Umlaute, Enter", KeymapToKC (0x1C, 0, 0) == 'Z' && KeymapToKC (0x1D, 1, 0) == 'y'
	       && KeymapToKC (0x34, 0, 0) == '{' && KeymapToKC (0x28, 0, 0) == 13 && KeymapToKC (0x14, 0, 1) == '@'
	       && KeymapToKC (0xFF, 0, 0) == 0);

	// menus
	static const TMenuHost Host = { List, Load, Save, Reset, Nothing, Nothing, HasUSB, Info };
	MenuInit (&Host, &s_Set, "v0.1"); MenuFontFromCaos (Rom[KcRomCaosE]);
	MenuKey (MenuKeyF12); for (int i = 0; i < 30; i++) MenuKey (MenuKeyDown);
	MenuDraw (s_Buf, KcPicture ()); MenuShot ("m1_programme");
	MenuKey (MenuKeyHome); MenuKey (MenuKeyDown); MenuKey (MenuKeyEnter); MenuKey (MenuKeyEnd); MenuKey (MenuKeyEnter);
	Check ("Programm aus Unterordner", !strcmp (s_Loaded, "SPIELE1/PROGRAMM02.KCC") && !MenuIsOpen ());
	MenuKey (MenuKeyF12); MenuKey (MenuKeyBack); MenuKey (MenuKeyUp); MenuKey (MenuKeyUp); MenuKey (MenuKeyEnter);
	Check ("Zurueck nach oben, Liste laeuft um", !strcmp (s_Loaded, "PROGRAMM59.KCC"));
	MenuKey (MenuKeyF12); MenuKey (MenuKeyRight); MenuKey (MenuKeyEnter);
	Check ("Reiter RESET", s_nReset == 1 && !MenuIsOpen ()); Run (nBoot + 50);

	MenuKey (MenuKeyF11); MenuDraw (s_Buf, KcPicture ()); MenuShot ("m2_system");
	MenuKey (MenuKeyEnter); MenuKey (MenuKeyRight);
	Check ("Rechner gewaehlt, laeuft noch nicht", s_Set.nModel == KcModel3 && KcModel () == KcModel4);
	MenuDraw (s_Buf, KcPicture ()); MenuShot ("k4_menue");
	MenuKey (MenuKeyDown); MenuKey (MenuKeyEnter);
	Check ("RESET schaltet um", KcModel () == KcModel3 && !MenuIsOpen ());
	Run (150); MenuKey (MenuKeyF11); MenuKey (MenuKeyEnter); MenuKey (MenuKeyLeft); MenuKey (MenuKeyEsc);
	MenuDraw (s_Buf, KcPicture ()); MenuShot ("k5_menue");
	KcReset (); Run (nBoot + 50); Check ("und zurueck", KcModel () == KcModel4);
	MenuKey (MenuKeyDown); MenuKey (MenuKeyEnter); MenuKey (MenuKeyDown); MenuKey (MenuKeyRight); MenuKey (MenuKeyRight);
	Check ("Modul gewaehlt", s_Set.nModule[1] == KcModM011 && s_Set.nModule[0] == 0);
	MenuDraw (s_Buf, KcPicture ()); MenuShot ("m3_module");
	MenuKey (MenuKeyEsc); Check ("Esc geht erst nach links", MenuIsOpen ());
	for (int a = 2; a < 10; a++)
	{
		char Name[32]; snprintf (Name, sizeof Name, "m4_%d", a);
		MenuKey (MenuKeyDown); MenuDraw (s_Buf, KcPicture ()); MenuShot (Name);
	}
	for (int i = 0; i < 5; i++) MenuKey (MenuKeyUp);
	MenuKey (MenuKeyEnter); Check ("Speichern", s_nSaved == 1);
	MenuDraw (s_Buf, KcPicture ()); MenuShot ("m5_speichern");
	MenuKey (MenuKeyDown); MenuKey (MenuKeyEnter); Check ("Standard", s_Set.nModule[1] == 0 && s_Set.nVolume == 7);
	// picture: every mode survives writing and reading
	{
		int bOK = 1;
		char Text[512];
		for (unsigned r = 0; r < HdmiCount (); r++) for (unsigned h = 0; h < 2; h++) for (unsigned st = 0; st < 3; st++)
		{
			THdmiMode M = { r, h, HdmiCount () - 1 - r, 1 - h, st }, N;
			unsigned n = HdmiBuild (&M, Text);
			HdmiParse (Text, &N);
			if (n > 400 || memcmp (&M, &N, sizeof M)) bOK = 0;
			if (st == 0 && (r == 3 || r == 5)) printf ("--- %s %s\n%s", HdmiName (r), h ? "60" : "50", Text);
		}
		THdmiMode N;
		static const char *const Bad[] = { "", "#KC85", "hdmi_group=1", "#KC85 z z z z z\r\n", "#KC85 a b" };
		for (int i = 0; i < 5; i++) { HdmiParse (Bad[i], &N); if (N.nResolution || N.nStatus) bOK = 0; }
		Check ("HDMI-Modi schreiben und lesen", bOK);
		MenuKey (MenuKeyHome); MenuKey (MenuKeyDown); MenuKey (MenuKeyDown); MenuKey (MenuKeyEnter);
		MenuKey (MenuKeyDown); MenuKey (MenuKeyRight); Check ("Bildrate fest bei automatisch", s_Set.n60Hz == 0);
		MenuKey (MenuKeyUp); for (int i = 0; i < 3; i++) MenuKey (MenuKeyRight);
		MenuKey (MenuKeyDown); MenuKey (MenuKeyRight);
		Check ("1080p 60 Hz gewaehlt", s_Set.nResolution == 3 && s_Set.n60Hz == 1);
		MenuDraw (s_Buf, KcPicture ()); MenuShot ("m8_bild");
		MenuKey (MenuKeyEsc);
	}

	// picture shape on the glass must be 5:4 (320x256 square pixels)
	{
		static const unsigned Sig[][2] = { {1280,720}, {1920,1080}, {1280,1024}, {1024,768}, {1440,900}, {1680,1050}, {1920,1200}, {3840,2160}, {640,480} };
		static const unsigned Pan[][2] = { {1280,1024}, {1024,768}, {1440,900}, {1920,1080}, {3840,2160}, {0,0} };
		int bOK = 1;
		static TScaleMap M;
		for (int i = 0; i < 9; i++) for (int k = 0; k < 6; k++) for (int f = 0; f < ShapeCount; f++)
		{
			static const double F[] = { 0, 1.25, 4 / 3., 1.6, 16 / 9., 0 };
			TScreenLayout L;
			ScaleLayout (Sig[i][0], Sig[i][1], Pan[k][0], Pan[k][1], f, &L);
			double sig = (double) Sig[i][0] / Sig[i][1], pan = f == 0 && Pan[k][0] ? (double) Pan[k][0] / Pan[k][1] : F[f] ? F[f] : sig;
			double shape = (double) L.nPicWidth / (256 * L.nRepeat) * pan / sig;
			if (fabs ((double) L.nWidth / L.nHeight / sig - 1) > 0.03) bOK = 0;
			if (fabs (shape / 1.25 - 1) > 0.035 || L.nPicWidth > L.nWidth || L.nPicWidth < 640 || L.nPicWidth % 2 || L.nRepeat * 256 > L.nHeight)
			{
				printf ("Form: Signal %ux%u Panel %ux%u f%d -> %u/%u %.3f\n", Sig[i][0], Sig[i][1], Pan[k][0], Pan[k][1], f, L.nPicWidth, L.nWidth, shape);
				bOK = 0;
			}
			for (int w = 320; w <= 640; w += 320)
			{
				ScaleMap (&M, w, L.nPicWidth);
				for (unsigned x = 0; x < M.nWidth; x++) if (M.Left[x] + (M.Mix[x] ? 1 : 0) >= w) bOK = 0;
				if (M.Left[0] != 0 || M.Left[M.nWidth - 1] != w - 1) bOK = 0;
			}
		}
		Check ("Bildform stimmt auf allen Monitoren", bOK);

		// the case of the Dell P190S: 720p on 1280x1024, as seen on the glass
		TScreenLayout L;
		ScaleLayout (1280, 720, 1280, 1024, ShapeAuto, &L);
		printf ("Dell 5:4, Signal 720p: Bild %ux%u in %ux%u\n", L.nPicWidth, 256 * L.nRepeat, L.nWidth, L.nHeight);
		ScaleMap (&M, 640, L.nPicWidth);
		static uint32_t Out[2048];
		MenuDraw (s_Buf, KcPicture ());
		char Path[300]; snprintf (Path, sizeof Path, "%s/dell.ppm", s_pOut);
		FILE *fo = fopen (Path, "wb"); fprintf (fo, "P6 %u %u 255\n", L.nWidth, L.nHeight);
		uint32_t Pal[128]; for (int i = 0; i < 128; i++) Pal[i] = (i & 63) < 36 ? KcPalette ()[i & 63] >> (i & 64 ? 1 : 0) & (i & 64 ? 0x7F7F7F : 0xFFFFFF) : 0;
		for (unsigned y = 0; y < L.nHeight; y++)
		{
			memset (Out, 0, sizeof Out);
			int py = ((int) y - (int) (L.nHeight - 256 * L.nRepeat) / 2);
			if (py >= 0 && py < (int) (256 * L.nRepeat)) ScaleLine (&M, Out + (L.nWidth - L.nPicWidth) / 2, s_Buf + py / L.nRepeat * 640, Pal);
			for (unsigned x = 0; x < L.nWidth; x++) { fputc (Out[x], fo); fputc (Out[x] >> 8, fo); fputc (Out[x] >> 16, fo); }
		}
		fclose (fo);
	}

	// sound: USB only with a card, all others reachable
	for (int u = 0; u < 2; u++)
	{
		unsigned nSeen = 0;
		s_bUSB = u; MenuKey (MenuKeyHome);
		MenuKey (MenuKeyDown); MenuKey (MenuKeyDown); MenuKey (MenuKeyDown); MenuKey (MenuKeyEnter);
		for (int i = 0; i < 10; i++) { MenuKey (i < 5 ? MenuKeyRight : MenuKeyLeft); nSeen |= 1 << s_Set.nSound; }
		Check (u ? "Tonausgabe mit USB-Karte" : "Tonausgabe ohne USB-Karte", nSeen == (u ? 31u : 31u & ~(1u << MenuSoundUSB)));
		if (u) { while (s_Set.nSound != MenuSoundUSB) MenuKey (MenuKeyRight); MenuDraw (s_Buf, KcPicture ()); MenuShot ("m7_usb"); }
		MenuKey (MenuKeyEsc);
	}
	MenuKey (MenuKeyEsc); Check ("Esc schliesst", !MenuIsOpen ());

	// English: every page, only the language changes, the factory settings keep it
	{
		TSettings Old = s_Set;
		MenuKey (MenuKeyF11); MenuKey (MenuKeyHome); MenuKey (MenuKeyEnter); MenuKey (MenuKeyEnd); MenuKey (MenuKeyRight);
		Check ("Sprache Englisch", s_Set.nLanguage == MenuEnglish && !strcmp (MenuT ("a", "b"), "b"));
		Old.nLanguage = MenuEnglish; Check ("sonst unveraendert", !memcmp (&Old, &s_Set, sizeof Old));
		MenuDraw (s_Buf, KcPicture ()); MenuShot ("e_0r"); MenuKey (MenuKeyEsc);
		for (int a = 0; a < 10; a++)
		{
			char Name[32]; snprintf (Name, sizeof Name, "e_%d", a);
			MenuDraw (s_Buf, KcPicture ()); MenuShot (Name); MenuKey (MenuKeyDown);
		}
		for (int i = 0; i < 5; i++) MenuKey (MenuKeyDown);
		MenuKey (MenuKeyEnter); Check ("Standard behaelt die Sprache", s_Set.nLanguage == MenuEnglish && s_Set.nVolume == 7);
		MenuDraw (s_Buf, KcPicture ()); MenuShot ("e_std");
		MenuKey (MenuKeyF12); MenuDraw (s_Buf, KcPicture ()); MenuShot ("e_f12"); MenuKey (MenuKeyRight);
		MenuDraw (s_Buf, KcPicture ()); MenuShot ("e_reset"); MenuKey (MenuKeyEsc);
		MenuKey (MenuKeyF11); MenuKey (MenuKeyHome); MenuKey (MenuKeyEnter); MenuKey (MenuKeyEnd); MenuKey (MenuKeyEnter);
		Check ("und wieder Deutsch", s_Set.nLanguage == MenuGerman);
		MenuDraw (s_Buf, KcPicture ()); MenuShot ("e_de"); MenuKey (MenuKeyEsc); MenuKey (MenuKeyEsc);
	}
	MenuDrawMessage (s_Buf, "Erster Start", "Die SD-Karte wird eingerichtet.\n\nBitte nicht ausschalten!"); MenuShot ("m6_meldung");
	// every key in every place, 200000 random keys: nothing may crash or hang
	srand (1); for (int i = 0; i < 200000; i++) { MenuKey (rand () % 14); if (i % 50 == 0) MenuDraw (s_Buf, KcPicture ()); }
	Check ("Zufallstasten in den Menues", 1);
	printf (s_nBad ? "%d Fehler\n" : "alles ok\n", s_nBad);
	return s_nBad != 0;
}
