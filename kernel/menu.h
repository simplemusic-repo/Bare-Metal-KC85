//
// menu.h -- F11 settings (areas on the left, options on the right) and F12
// programs, arranged as in Pi4000, drawn with colours and character set of
// CAOS. 80x32 characters on 640x256 points; every line is shown twice.
// Platform independent, tested on a PC (tests/).
//
#ifndef _menu_h
#define _menu_h

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MENU_WIDTH	640
#define MENU_HEIGHT	256
#define MENU_DIM	64		// palette index + 64: the same colour, darker

#define MENU_MAX_FILES	1000
#define MENU_NAME	64

typedef struct
{
	char Name[MENU_NAME];
	bool bDir;
}
TMenuFile;

enum { MenuSoundAuto, MenuSoundJack, MenuSoundHDMI, MenuSoundUSB, MenuSoundOff, MenuSoundCount };
enum { MenuScanOff, MenuScanLight, MenuScanStrong, MenuScanCount };
enum { MenuGerman, MenuEnglish, MenuLanguageCount };

typedef struct
{
	unsigned nModule[2];		// KcMod...
	unsigned nSound;		// MenuSound...
	unsigned nVolume;		// 0..10
	unsigned nScanlines;		// MenuScan...
	unsigned nResolution, n60Hz;	// hdmimode.h
	unsigned nShape;		// scale.h
	unsigned nLine85_3;		// KcSetLine85_3()
	unsigned nModel;		// KcModel...
	unsigned nLanguage;		// MenuGerman, MenuEnglish: only the menus
}
TSettings;

enum { MenuInfoBoard, MenuInfoClock, MenuInfoTemperature, MenuInfoLoad, MenuInfoMonitor,
       MenuInfoUSBSound };

// provided by the kernel (or the test program)
typedef struct
{
	// fills the list, returns the number of entries; pPath is "" or "spiele/..."
	unsigned (*pListFiles) (const char *pPath, TMenuFile *pFiles, unsigned nMax);
	// loads a program; false: the menu stays open and shows the text
	bool (*pLoad) (const char *pPath, char *pText, unsigned nTextSize);
	bool (*pSave) (void);			// write the settings
	void (*pResetKC) (void);
	void (*pRestartPi) (void);
	void (*pPowerOff) (void);
	bool (*pHasUSBSound) (void);		// a USB sound card is there
	void (*pInfo) (unsigned nInfo, char *pText, unsigned nTextSize);
}
TMenuHost;

enum { MenuKeyNone, MenuKeyUp, MenuKeyDown, MenuKeyLeft, MenuKeyRight, MenuKeyPageUp,
       MenuKeyPageDown, MenuKeyHome, MenuKeyEnd, MenuKeyEnter, MenuKeyBack, MenuKeyEsc,
       MenuKeyF11, MenuKeyF12 };

void MenuDefaults (TSettings *pSettings);

// character set, 256 x 8 bytes with the codes of the KC: { | } ~ are ae oe ue sz
void MenuSetFont (const uint8_t *pFont);
void MenuFontFromCaos (const uint8_t *pCaosE);	// out of the CAOS E ROM

void MenuInit (const TMenuHost *pHost, TSettings *pSettings, const char *pVersion);
// one of the two, as chosen in the settings; for texts the host shows in a menu
const char *MenuT (const char *pGerman, const char *pEnglish);
bool MenuIsOpen (void);
void MenuKey (unsigned nKey);		// F11/F12 also open the menus

// pBuffer: MENU_WIDTH x MENU_HEIGHT palette indexes; pKC: KC picture behind the window
void MenuDraw (uint8_t *pBuffer, const uint8_t *pKC);

// a window with a message, lines separated by \n
void MenuDrawMessage (uint8_t *pBuffer, const char *pTitle, const char *pText);

#ifdef __cplusplus
}
#endif

#endif
