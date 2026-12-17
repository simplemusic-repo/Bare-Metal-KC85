//
// keymap.c
//
#include "keymap.h"

typedef struct { uint8_t nPlain, nShift; } TKey;

// The KC writes capitals without SHIFT and small letters with it.
// { | } ~ are the KC codes of the umlauts ae, oe, ue and of sz.
static const TKey s_Keys[0x65] =
{
	[0x1E] = { '1', '!' }, [0x1F] = { '2', '"' }, [0x20] = { '3', '@' },	// paragraph sign: @
	[0x21] = { '4', '$' }, [0x22] = { '5', '%' }, [0x23] = { '6', '&' },
	[0x24] = { '7', '/' }, [0x25] = { '8', '(' }, [0x26] = { '9', ')' },
	[0x27] = { '0', '=' },
	[0x28] = { 0x0D, 0x0E },	// ENTER
	[0x29] = { 0x03, 0x13 },	// Esc: BRK, STOP
	[0x2A] = { 0x01, 0x0F },	// Backspace: CLR
	[0x2B] = { 0x1B, 0x1B },	// Tab: ESC of CAOS 4.2
	[0x2C] = { ' ', ' ' },
	[0x2D] = { '~', '?' },		// sz
	[0x2E] = { '\'', 0x60 },
	[0x2F] = { '}', '}' },		// ue
	[0x30] = { '+', '*' },
	[0x31] = { '#', '\'' }, [0x32] = { '#', '\'' },
	[0x33] = { '|', '|' },		// oe
	[0x34] = { '{', '{' },		// ae
	[0x35] = { '^', '^' },
	[0x36] = { ',', ';' }, [0x37] = { '.', ':' }, [0x38] = { '-', '_' },
	[0x39] = { 0x16, 0x16 },	// Caps Lock: SHIFT LOCK
	[0x3A] = { 0xF1, 0xF7 }, [0x3B] = { 0xF2, 0xF8 }, [0x3C] = { 0xF3, 0xF9 },
	[0x3D] = { 0xF4, 0xFA }, [0x3E] = { 0xF5, 0xFB }, [0x3F] = { 0xF6, 0xFC },
	[0x40] = { 0xF7, 0xF7 }, [0x41] = { 0xF8, 0xF8 }, [0x42] = { 0xF9, 0xF9 },
	[0x43] = { 0xFA, 0xFA },
	[0x49] = { 0x1A, 0x14 },	// Insert: INS
	[0x4A] = { 0x10, 0x0C },	// Home: HOME, CLS
	[0x4B] = { 0x11, 0x11 },	// Page Up
	[0x4C] = { 0x1F, 0x02 },	// Delete: DEL, delete line
	[0x4D] = { 0x18, 0x18 },	// End: end of line
	[0x4E] = { 0x12, 0x12 },	// Page Down
	[0x4F] = { 0x09, 0x18 }, [0x50] = { 0x08, 0x19 },
	[0x51] = { 0x0A, 0x12 }, [0x52] = { 0x0B, 0x11 },
	[0x54] = { '/', '/' }, [0x55] = { '*', '*' }, [0x56] = { '-', '-' },
	[0x57] = { '+', '+' }, [0x58] = { 0x0D, 0x0E },
	[0x59] = { '1', '1' }, [0x5A] = { '2', '2' }, [0x5B] = { '3', '3' },
	[0x5C] = { '4', '4' }, [0x5D] = { '5', '5' }, [0x5E] = { '6', '6' },
	[0x5F] = { '7', '7' }, [0x60] = { '8', '8' }, [0x61] = { '9', '9' },
	[0x62] = { '0', '0' }, [0x63] = { ',', ',' },
	[0x64] = { '<', '>' },
};

uint8_t KeymapToKC (uint8_t nUsage, bool bShift, bool bAltGr)
{
	if (bAltGr)
	{
		switch (nUsage)
		{
		case 0x14: return '@';		// Q
		case 0x64: return 0x5C;		// | as on the key
		case 0x24: case 0x25: return 0x5B;	// 7 8 [ : full block
		case 0x26: case 0x27: return 0x5D;	// 9 0 ] : not sign
		default:   return 0;
		}
	}
	if (nUsage >= 0x04 && nUsage <= 0x1D)
	{
		uint8_t c = 'A' + nUsage - 0x04;
		if (c == 'Y') c = 'Z';		// QWERTZ
		else if (c == 'Z') c = 'Y';
		return bShift ? c + 0x20 : c;
	}
	if (nUsage >= sizeof s_Keys / sizeof s_Keys[0]) return 0;
	return bShift ? s_Keys[nUsage].nShift : s_Keys[nUsage].nPlain;
}
