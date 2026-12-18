//
// kernel.h
//
#ifndef _kernel_h
#define _kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/serial.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/bcmframebuffer.h>
#include <circle/cputhrottle.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbkeyboard.h>
#include <circle/sound/soundbasedevice.h>
#include <circle/spinlock.h>
#include <SDCard/emmc.h>
#include "logbuffer.h"
#include "menu.h"
#include "hdmimode.h"
#include "scale.h"

class CKernel
{
public:
	CKernel (void);

	boolean Initialize (void);
	void Run (void);

private:
	bool InitScreen (void);
	u8 *NextPage (void);
	void FlipPage (void);
	void DrawPicture (const u8 *pPicture, unsigned nPitch, const TScaleMap *pMap, const u32 *pLower);
	void ShowKC (void);
	void ShowMenuPicture (void);
	void Message (const char *pTitle, const char *pText);

	void MeasureRefresh (void);
	bool SaveHdmi (void);
	void CheckHdmi (void);			// try a new mode, go back without Enter

	bool LoadRoms (void);
	void LoadSettings (void);

	void StartSound (void);
	void UpdateUSBSound (void);		// start, unplug, plug in again
	static bool HasUSBSound (void);
	static void Audio (const float *pSamples, int nSamples);

	void UpdateKeyboard (void);
	static void KeyStatus (unsigned char ucModifiers, const unsigned char RawKeys[6]);
	static void KeyboardRemoved (CDevice *pDevice, void *pContext);
	void HandleKeys (void);
	void HandleKey (bool bDown, u8 ucUsage, u8 ucModifiers);
	void ReleaseKeys (void);

	// menu callbacks
	static unsigned ListFiles (const char *pPath, TMenuFile *pFiles, unsigned nMax);
	static bool LoadProgram (const char *pPath, char *pText, unsigned nTextSize);
	static bool SaveSettings (void);
	static void ResetKC (void);
	static void RestartPi (void);
	static void PowerOff (void);
	static void Info (unsigned nInfo, char *pText, unsigned nTextSize);

private:
	// do not change this order
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CCPUThrottle		m_CPUThrottle;
	CSerialDevice		m_Serial;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogBuffer		m_LogBuffer;
	CLogger			m_Logger;
	CUSBHCIDevice		m_USBHCI;
	CEMMCDevice		m_EMMC;

	CBcmFrameBuffer		*m_pFrameBuffer;
	unsigned		m_nPage;
	TScreenLayout		m_Layout;
	unsigned		m_nShape;		// as drawn now
	unsigned		m_nOffsetX, m_nOffsetY;
	unsigned		m_nMonitorWidth, m_nMonitorHeight;
	unsigned		m_nRefreshUs;		// 0: not known
	bool			m_bVSync;		// 50 Hz monitor: it sets the pace
	THdmiMode		m_Hdmi;			// as started

	CSoundBaseDevice	*m_pSound;
	unsigned		m_nSampleRate;
	bool			m_bMute;
	bool			m_bUSBSound;		// chosen at the start
	bool			m_bUSBFailed;		// this card does not work

	CUSBKeyboardDevice * volatile m_pKeyboard;

	TSettings		m_Settings;
	unsigned		m_nFrameTicks;		// average us per KC frame

	static CKernel *s_pThis;
};

#endif
