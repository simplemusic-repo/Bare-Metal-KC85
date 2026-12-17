//
// logbuffer.h -- log target: kept in memory, echoed to the serial port and,
// only if sys/log.txt exists on the data partition, written to that file.
//
#ifndef _logbuffer_h
#define _logbuffer_h

#include <circle/device.h>
#include <circle/spinlock.h>
#include <circle/types.h>

class CLogBuffer : public CDevice
{
public:
	CLogBuffer (CDevice *pSerial);

	int Write (const void *pBuffer, size_t nCount) override;

	void EnableFile (void);		// call after mounting; looks for sys/log.txt
	void Flush (void);		// main loop only, not from interrupts

private:
	CDevice *m_pSerial;
	CSpinLock m_Lock;
	bool m_bFile;
	unsigned m_nUsed, m_nWritten;
	char m_Buffer[128 * 1024];
};

#endif
