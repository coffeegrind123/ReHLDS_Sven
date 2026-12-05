#include "precompiled.h"
#include "rehlds_tests_shared.h"
#include "cppunitlite/TestHarness.h"

TEST(BitsWritingReading, MSG, 1000)
{
	byte localBuf[1024];

	sizebuf_t *buf = &net_message;
	buf->buffername = "net_message";
	buf->data = localBuf;
	buf->maxsize = sizeof(localBuf);
	buf->cursize = 0;
	buf->flags = SIZEBUF_CHECK_OVERFLOW;

	uint32 ff1 = ((uint32)1 << 31) - 1;
	uint32 ff2 = ((uint32)1 << 9) - 1;
	uint32 ff3 = 0xFFFFFFFF;

	uint32 t1, t2, t3;

	SZ_Clear(buf);

	MSG_StartBitWriting(buf);
	MSG_WriteBits(ff1, 31);
	MSG_WriteBits(ff2, 9);
	MSG_EndBitWriting(buf);

	MSG_BeginReading();

	MSG_StartBitReading(buf);
	t1 = MSG_ReadBits(31);
	t2 = MSG_ReadBits(9);
	MSG_EndBitReading(buf);

	UINT32_EQUALS("31/9 Read failed (31)", ff1, t1);
	UINT32_EQUALS("31/9 Read failed (9)", ff2, t2);


	SZ_Clear(buf);

	MSG_StartBitWriting(buf);
	MSG_WriteBits(ff2, 9);
	MSG_WriteBits(ff1, 31);
	MSG_EndBitWriting(buf);

	MSG_BeginReading();

	MSG_StartBitReading(buf);
	t2 = MSG_ReadBits(9);
	t1 = MSG_ReadBits(31);
	MSG_EndBitReading(buf);

	UINT32_EQUALS("9/31 Read failed (9)", ff1, t1);
	UINT32_EQUALS("9/31 Read failed (31)", ff2, t2);



	SZ_Clear(buf);

	MSG_StartBitWriting(buf);
	MSG_WriteBits(ff2, 9);
	MSG_WriteBits(ff3, 32);
	MSG_WriteBits(ff1, 31);
	MSG_EndBitWriting(buf);

	MSG_BeginReading();

	MSG_StartBitReading(buf);
	t2 = MSG_ReadBits(9);
	t3 = MSG_ReadBits(32);
	t1 = MSG_ReadBits(31);
	MSG_EndBitReading(buf);

	UINT32_EQUALS("9/32/31 Read failed (9)", ff1, t1);
	UINT32_EQUALS("9/32/31 Read failed (32)", ff3, t3);
	UINT32_EQUALS("9/32/31 Read failed (31)", ff2, t2);


	uint32 a2, a1 = 5;
	uint32 b2, b1 = 0xEFEF;
	uint32 c2, c1 = 0x7AAEAEAE;

	SZ_Clear(buf);

	MSG_StartBitWriting(buf);
	MSG_WriteBits(c1, 31);
	MSG_EndBitWriting(buf);

	MSG_BeginReading();

	MSG_StartBitReading(buf);
	c2 = MSG_ReadBits(31);
	MSG_EndBitReading(buf);

	UINT32_EQUALS("31 Read failed", c1, c2);

	SZ_Clear(buf);

	MSG_StartBitWriting(buf);
	MSG_WriteBits(a1, 7);
	MSG_WriteBits(b1, 16);
	MSG_WriteBits(c1, 31);
	MSG_EndBitWriting(buf);

	MSG_BeginReading();

	MSG_StartBitReading(buf);
	a2 = MSG_ReadBits(7);
	b2 = MSG_ReadBits(16);
	c2 = MSG_ReadBits(31);
	MSG_EndBitReading(buf);

	UINT32_EQUALS("7/16/31 Read failed", a1, a2);
	UINT32_EQUALS("7/16/31 Read failed", b1, b2);
	UINT32_EQUALS("7/16/31 Read failed", c1, c2);


	SZ_Clear(buf);

	MSG_StartBitWriting(buf);
	MSG_WriteBits(a1, 7);
	MSG_WriteBits(b1, 16);
	MSG_WriteBits(c1, 31);
	MSG_WriteBits(a1, 7);
	MSG_WriteBits(b1, 16);
	MSG_WriteBits(c1, 31);

	MSG_EndBitWriting(buf);

	MSG_BeginReading();

	MSG_StartBitReading(buf);
	a2 = MSG_ReadBits(7);
	b2 = MSG_ReadBits(16);
	c2 = MSG_ReadBits(31);
	UINT32_EQUALS("7/16/31 Read failed", a1, a2);
	UINT32_EQUALS("7/16/31 Read failed", b1, b2);
	UINT32_EQUALS("7/16/31 Read failed", c1, c2);

	a2 = MSG_ReadBits(7);
	b2 = MSG_ReadBits(16);
	c2 = MSG_ReadBits(31);
	UINT32_EQUALS("7/16/31 Read failed", a1, a2);
	UINT32_EQUALS("7/16/31 Read failed", b1, b2);
	UINT32_EQUALS("7/16/31 Read failed", c1, c2);

	MSG_EndBitReading(buf);

}

// A WAD texture lump must hold the miptex header, its 4 mip levels, the palette size and the
// palette. Sven Co-op's official map snd ships 1024x1024 textures (snd.wad snd_road2a..d,
// 1,393,452 bytes each); Mod_LoadTextures read every WAD lump into a 348,996-byte stack
// buffer, ran off the top of the stack and crashed the server on every changelevel to snd.
TEST(MiptexLumpBytes, Textures, 1000) {
	struct testdata_t {
		unsigned width, height;
		int palette;	// colours, written after the pixels when the lump holds that field
		int size;	// the lump's size on disk
		int expected;	// TEX_MiptexLumpBytes: the bytes the texture needs, or 0
	};

	const int hdr = (int)sizeof(miptex_t);
	const int px16 = 85 * 16 * 16 / 64;
	const int px1k = 85 * 1024 * 1024 / 64;
	testdata_t testdata[] = {
		{ 16, 16, 256, hdr + px16 + 2 + 768, hdr + px16 + 2 + 768 },
		{ 1024, 1024, 256, 1393452, 1393450 },		// snd_road2a as snd.wad has it: 2 bytes of padding
		{ 1024, 1024, 256, 1393450, 1393450 },		// exactly
		{ 1024, 1024, 256, 1393449, 0 },		// palette cut short
		{ 1024, 1024, 256, hdr + px1k + 1, 0 },		// palette size cut short
		{ 1024, 1024, 256, hdr + 1000, 0 },		// ends inside the pixels
		{ 16, 16, 0, hdr + px16 + 2, hdr + px16 + 2 },
		{ 16, 16, 0, hdr - 1, 0 },			// not even a header
		{ 0, 16, 0, hdr + 2, 0 },			// no pixels
		{ 8192, 8192, 256, hdr + 2, 0 },		// beyond any engine's limit
		{ 0xFFFFFFF0u, 16, 256, hdr + 2, 0 },		// would overflow the arithmetic
	};

	for (int i = 0; i < ARRAYSIZE(testdata); i++) {
		testdata_t* d = &testdata[i];
		std::vector<unsigned char> lump(d->size > hdr ? d->size : hdr, 0);
		miptex_t* mt = (miptex_t*)lump.data();
		mt->width = d->width;
		mt->height = d->height;

		const long long pixels = 85LL * d->width * d->height / 64;
		if (pixels >= 0 && hdr + pixels + 2 <= (long long)lump.size())
			*(uint16*)(lump.data() + hdr + pixels) = (uint16)d->palette;

		LONGS_EQUAL("miptex lump bytes", d->expected, TEX_MiptexLumpBytes(mt, d->size));
	}
}
