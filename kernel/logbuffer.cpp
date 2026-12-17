//
// logbuffer.cpp
//
#include "logbuffer.h"
#include <circle/util.h>
#include <fatfs/ff.h>

#define LOG_FILE	"SD:/sys/log.txt"

CLogBuffer::CLogBuffer (CDevice *pSerial)
:	m_pSerial (pSerial),
	m_Lock (IRQ_LEVEL),
	m_bFile (false),
	m_nUsed (0),
	m_nWritten (0)
{
}

int CLogBuffer::Write (const void *pBuffer, size_t nCount)
{
	m_Lock.Acquire ();
	if (m_nUsed + nCount <= sizeof m_Buffer)	// full: the beginning matters more
	{
		memcpy (m_Buffer + m_nUsed, pBuffer, nCount);
		m_nUsed += nCount;
	}
	m_Lock.Release ();
	if (m_pSerial) m_pSerial->Write (pBuffer, nCount);
	return (int) nCount;
}

void CLogBuffer::EnableFile (void)
{
	FILINFO Info;
	m_bFile = f_stat (LOG_FILE, &Info) == FR_OK;
	if (!m_bFile) return;
	FIL File;
	if (f_open (&File, LOG_FILE, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) f_close (&File);
	Flush ();
}

void CLogBuffer::Flush (void)
{
	unsigned nUsed = m_nUsed;
	if (!m_bFile || nUsed == m_nWritten) return;
	FIL File;
	if (f_open (&File, LOG_FILE, FA_WRITE | FA_OPEN_APPEND) != FR_OK) return;
	UINT nDone;
	f_write (&File, m_Buffer + m_nWritten, nUsed - m_nWritten, &nDone);
	f_close (&File);
	m_nWritten = nUsed;
}
