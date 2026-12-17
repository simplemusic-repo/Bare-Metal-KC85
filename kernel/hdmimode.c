//
// hdmimode.c
//
#include "hdmimode.h"
#include <string.h>

// 50 Hz PC modes do not exist as standard modes: the firmware computes them
// (hdmi_cvt=width height rate aspect margins interlace reduced blanking)
static const struct { const char *pName, *p50, *p60; } s_Modes[] =
{
	{ "automatisch",	"", "" },
	{ "576p/480p (TV)",	"1 17", "1 2" },
	{ "720p (TV)",		"1 19", "1 4" },
	{ "1080p (TV)",		"1 31", "1 16" },
	{ "1024x768 (PC)",	"1024 768 50 1 0 0 0", "2 16" },
	{ "1280x1024 (PC)",	"1280 1024 50 4 0 0 0", "2 35" },
	{ "1440x900 (PC)",	"1440 900 50 5 0 0 0", "2 47" },
	{ "1680x1050 (PC)",	"1680 1050 50 5 0 0 0", "2 58" },
	{ "1920x1080 (PC)",	"1920 1080 50 3 0 0 0", "2 82" },
	{ "1920x1200 (PC)",	"1920 1200 50 5 0 0 0", "2 68" },
};
#define COUNT	(sizeof s_Modes / sizeof s_Modes[0])

unsigned HdmiCount (void)
{
	return COUNT;
}

const char *HdmiName (unsigned nResolution)
{
	return s_Modes[nResolution < COUNT ? nResolution : 0].pName;
}

static void Put (char *pText, const char *pKey, const char *pPort, const char *pValue)
{
	strcat (pText, pKey);
	strcat (pText, pPort);
	strcat (pText, "=");
	strncat (pText, pValue, 24);
	strcat (pText, "\r\n");
}

static void Mode (char *pText, const char *pPort, const char *pMode)
{
	if (pMode[1] == ' ')		// "group mode"
	{
		char Group[2] = { pMode[0], 0 };
		Put (pText, "hdmi_group", pPort, Group);
		Put (pText, "hdmi_mode", pPort, pMode + 2);
		return;
	}
	Put (pText, "hdmi_group", pPort, "2");
	Put (pText, "hdmi_mode", pPort, "87");
	Put (pText, "hdmi_cvt", pPort, pMode);
}

unsigned HdmiBuild (const THdmiMode *pMode, char *pText)
{
	// first line, for this program: resolution, rate, the same before, status
	char Line[] = "#KC85 a a a a a\r\n";
	Line[6] += pMode->nResolution;
	Line[8] += pMode->n60Hz;
	Line[10] += pMode->nOldResolution;
	Line[12] += pMode->nOld60Hz;
	Line[14] += pMode->nStatus;
	strcpy (pText, Line);
	if (pMode->nResolution != HDMI_AUTO && pMode->nResolution < COUNT)
	{
		const char *p = pMode->n60Hz ? s_Modes[pMode->nResolution].p60 : s_Modes[pMode->nResolution].p50;
		strcat (pText, "[all]\r\n");
		Mode (pText, "", p);
		strcat (pText, "[pi4]\r\n");	// the second socket
		Mode (pText, ":1", p);
		strcat (pText, "[all]\r\n");
	}
	return strlen (pText);
}

void HdmiParse (const char *pText, THdmiMode *pMode)
{
	memset (pMode, 0, sizeof *pMode);
	pMode->nStatus = HdmiOK;
	if (strncmp (pText, "#KC85 ", 6) != 0 || strlen (pText) < 15) return;
	THdmiMode M;
	M.nResolution = (unsigned) (pText[6] - 'a');
	M.n60Hz = (unsigned) (pText[8] - 'a');
	M.nOldResolution = (unsigned) (pText[10] - 'a');
	M.nOld60Hz = (unsigned) (pText[12] - 'a');
	M.nStatus = (unsigned) (pText[14] - 'a');
	if (   M.nResolution < COUNT && M.nOldResolution < COUNT
	    && M.n60Hz < 2 && M.nOld60Hz < 2 && M.nStatus <= HdmiTrying) *pMode = M;
}
