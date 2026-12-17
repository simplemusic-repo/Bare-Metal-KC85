//
// storage.cpp
//
#include "storage.h"
#include <circle/logger.h>
#include <circle/string.h>
#include <circle/util.h>
#include <fatfs/ff.h>

static const char From[] = "storage";

PARTITION VolToPart[FF_VOLUMES] =
{
	{0, 2}, {0, 1}, {2, 0}, {3, 0}, {4, 0}, {5, 0}, {6, 0}
};

static CDevice *s_pCard;
static FATFS s_Data, s_Boot;

static u32 Le32 (const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32) p[3] << 24; }
static void SetLe32 (u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static bool ReadSec (u64 nSector, u8 *pBuf)
{
	return s_pCard->Seek (nSector * 512) == nSector * 512 && s_pCard->Read (pBuf, 512) == 512;
}

static bool WriteSec (u64 nSector, const u8 *pBuf)
{
	return s_pCard->Seek (nSector * 512) == nSector * 512 && s_pCard->Write (pBuf, 512) == 512;
}

static bool CopyFile (const char *pFrom, const char *pTo)
{
	static u8 Buffer[64 * 1024] __attribute__ ((aligned (64)));
	static FIL In, Out;
	if (f_open (&In, pFrom, FA_READ) != FR_OK) return false;
	if (f_open (&Out, pTo, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { f_close (&In); return false; }
	bool bOK = true;
	for (;;)
	{
		UINT nRead, nWritten;
		if (f_read (&In, Buffer, sizeof Buffer, &nRead) != FR_OK) { bOK = false; break; }
		if (nRead == 0) break;
		if (f_write (&Out, Buffer, nRead, &nWritten) != FR_OK || nWritten != nRead) { bOK = false; break; }
	}
	f_close (&In);
	if (f_close (&Out) != FR_OK) bOK = false;
	return bOK;
}

static bool CopyTree (const char *pFrom, const char *pTo, bool bOverwrite)
{
	DIR Dir;
	FILINFO Info;
	if (f_opendir (&Dir, pFrom) != FR_OK) return false;
	bool bOK = true;
	while (f_readdir (&Dir, &Info) == FR_OK && Info.fname[0])
	{
		CString Src, Dst;
		Src.Format ("%s/%s", pFrom, Info.fname);
		Dst.Format ("%s/%s", pTo, Info.fname);
		if (Info.fattrib & AM_DIR)
		{
			FRESULT r = f_mkdir (Dst);
			if ((r != FR_OK && r != FR_EXIST) || !CopyTree (Src, Dst, bOverwrite)) bOK = false;
			continue;
		}
		FILINFO Exist;
		if (!bOverwrite && f_stat (Dst, &Exist) == FR_OK) continue;	// the user's file stays
		if (!CopyFile (Src, Dst)) bOK = false;
	}
	f_closedir (&Dir);
	return bOK;
}

static bool MountData (void)
{
	FRESULT r = f_mount (&s_Data, "SD:", 1);
	if (r != FR_OK) CLogger::Get ()->Write (From, LogWarning, "data partition: mount error %d", (int) r);
	return r == FR_OK;
}

static void CopyStarterFiles (bool bOverwrite)
{
	if (f_mount (&s_Boot, "SD2:", 1) != FR_OK) return;
	bool bOK = CopyTree ("SD2:/data", "SD:", bOverwrite);
	CLogger::Get ()->Write (From, bOK ? LogNotice : LogError, "starter files %s", bOK ? "copied" : "NOT complete");
	f_mount (0, "SD2:", 0);
}

bool StorageInit (CDevice *pCard, u64 ullCardSize, TStorageProgress *pProgress)
{
	s_pCard = pCard;
	CLogger *pLog = CLogger::Get ();
	static u8 Mbr[512] __attribute__ ((aligned (64))), Vbr[512] __attribute__ ((aligned (64)));
	u64 nCard = ullCardSize / 512;
	if (nCard == 0 || !ReadSec (0, Mbr) || Mbr[510] != 0x55 || Mbr[511] != 0xAA)
	{
		pLog->Write (From, LogError, "no partition table");
		return false;
	}
	u8 *p1 = Mbr + 446, *p2 = p1 + 16;

	if (p2[4] == 0x07 && Le32 (p2 + 8) != 0 && MountData ())
	{
		pLog->Write (From, LogNotice, "data partition %u MB", Le32 (p2 + 12) / 2048);
		// card of v0.01, or power lost between formatting and copying
		FILINFO Info;
		if (f_stat ("SD:/rom", &Info) != FR_OK) CopyStarterFiles (false);
		return true;
	}

	// first start
	u64 nStart = ((u64) Le32 (p1 + 8) + Le32 (p1 + 12) + 8191) & ~8191ull;	// 4 MB aligned
	if (p2[4] != 0 && p2[4] != 0x07)
	{
		pLog->Write (From, LogError, "second partition is not ours (type %02X)", p2[4]);
		return false;
	}
	if (nStart + 64 * 2048 > nCard)
	{
		pLog->Write (From, LogError, "card too small");
		return false;
	}
	u64 nSize = nCard - nStart;
	if (nStart + nSize > 0xFFFFFFFFull) nSize = 0xFFFFFFFFull - nStart;

	// The image was written again over a used card: the data partition is
	// still there, only its entry is missing. Take it back, format nothing.
	bool bKeep = false;
	if (ReadSec (nStart, Vbr) && memcmp (Vbr + 3, "EXFAT   ", 8) == 0 && Vbr[510] == 0x55 && Vbr[511] == 0xAA)
	{
		u64 nLen = 0;
		for (int i = 7; i >= 0; i--) nLen = nLen << 8 | Vbr[72 + i];
		if (nLen > 0 && nStart + nLen <= nCard) { nSize = nLen; bKeep = true; }
	}

	memset (p2, 0, 16);
	p2[1] = 0xFE; p2[2] = 0xFF; p2[3] = 0xFF;	// CHS: "use LBA"
	p2[4] = 0x07;
	p2[5] = 0xFE; p2[6] = 0xFF; p2[7] = 0xFF;
	SetLe32 (p2 + 8, (u32) nStart);
	SetLe32 (p2 + 12, (u32) nSize);
	if (!WriteSec (0, Mbr))
	{
		pLog->Write (From, LogError, "cannot write to the card");
		return false;
	}
	unsigned nMB = (unsigned) (nSize / 2048);

	if (bKeep && MountData ())
	{
		pLog->Write (From, LogNotice, "data partition found again (%u MB)", nMB);
		CopyStarterFiles (false);
		return true;
	}

	CString Text;
	Text.Format ("Die SD-Karte wird eingerichtet.\n\n"
		     "Datenpartition KC85: %u MB\n\n"
		     "Das dauert nur ein paar Sekunden.\n"
		     "Bitte nicht ausschalten!", nMB);
	if (pProgress) (*pProgress) (Text);
	pLog->Write (From, LogNotice, "first start: exFAT data partition %u MB", nMB);

	static const MKFS_PARM Parm = { FM_EXFAT, 0, 0, 0, 32768 };
	static u8 Work[256 * 1024] __attribute__ ((aligned (64)));	// the SD host takes 512 KB at most
	FRESULT r = f_mkfs ("SD:", &Parm, Work, sizeof Work);
	if (r != FR_OK)
	{
		pLog->Write (From, LogError, "formatting failed (%d)", (int) r);
		memset (p2, 0, 16);
		WriteSec (0, Mbr);
		return false;
	}
	if (!MountData ()) return false;
	f_setlabel ("SD:KC85");
	CopyStarterFiles (true);
	return true;
}

bool StorageMountBoot (void)
{
	return f_mount (&s_Boot, "SD2:", 1) == FR_OK;
}

void StorageClose (void)
{
	f_mount (0, "SD2:", 0);
	f_mount (0, "SD:", 0);
}

int StorageLoad (const char *pPath, void *pBuffer, unsigned nMax)
{
	static FIL File;
	if (f_open (&File, pPath, FA_READ) != FR_OK) return -1;
	int nResult = -1;
	UINT nRead;
	if (f_size (&File) <= nMax && f_read (&File, pBuffer, (UINT) f_size (&File), &nRead) == FR_OK)
	{
		nResult = (int) nRead;
	}
	f_close (&File);
	return nResult;
}

bool StorageSave (const char *pPath, const void *pBuffer, unsigned nSize)
{
	static FIL File;
	if (f_open (&File, pPath, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
	UINT nWritten = 0;
	bool bOK = f_write (&File, pBuffer, nSize, &nWritten) == FR_OK && nWritten == nSize;
	return f_close (&File) == FR_OK && bOK;
}
