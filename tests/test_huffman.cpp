/*
===========================================================================
Copyright (C) 2026 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// Added in OPM
//  Check round trips and decoded lengths when the compressed input ends early.

#include "../code/qcommon/qcommon.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition);       \
            std::abort();                                                                      \
        }                                                                                      \
    } while (false)

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void PoisonStack()
{
    volatile byte scratch[65536];
    for (size_t i = 0; i < sizeof(scratch); ++i) {
        scratch[i] = 0xA5;
    }
}

static msg_t MakeMsg(byte *data, int maxsize, int cursize)
{
    msg_t msg = {};
    msg.data    = data;
    msg.maxsize = maxsize;
    msg.cursize = cursize;
    return msg;
}

static void TestRoundTripAtOffset13()
{
    constexpr int kOffset = 13;
    const byte    header[kOffset] = {0xff, 0xff, 0xff, 0xff, 0x01, 'c', 'o', 'n', 'n', 'e', 'c', 't', ' '};
    const char   *payload = "connect \"\\name\\test\\rate\\25000\\protocol\\15\"";
    const int     payloadLen = static_cast<int>(std::strlen(payload));

    std::vector<byte> buf(4096, 0x5A);
    std::memcpy(buf.data(), header, kOffset);
    std::memcpy(buf.data() + kOffset, payload, payloadLen);

    msg_t msg = MakeMsg(buf.data(), static_cast<int>(buf.size()), kOffset + payloadLen);
    Huff_Compress(&msg, kOffset);
    CHECK(std::memcmp(buf.data(), header, kOffset) == 0);

    Huff_Decompress(&msg, kOffset);
    CHECK(std::memcmp(buf.data(), header, kOffset) == 0);
    CHECK(msg.cursize == kOffset + payloadLen);
    CHECK(std::memcmp(buf.data() + kOffset, payload, payloadLen) == 0);
}

static void TestBoundarySizesAndOffsets()
{
    constexpr int     kOffset = 13;
    std::vector<byte> buf(256, 0x5A);

    msg_t oneByte = MakeMsg(buf.data(), static_cast<int>(buf.size()), kOffset + 1);
    Huff_Decompress(&oneByte, kOffset);
    CHECK(oneByte.cursize == kOffset);

    msg_t zeroBytes = MakeMsg(buf.data(), static_cast<int>(buf.size()), kOffset);
    Huff_Decompress(&zeroBytes, kOffset);
    CHECK(zeroBytes.cursize == kOffset);

    msg_t negOffset = MakeMsg(buf.data(), static_cast<int>(buf.size()), kOffset + 4);
    Huff_Decompress(&negOffset, -1);
    CHECK(negOffset.cursize == kOffset + 4);

    msg_t pastCursize = MakeMsg(buf.data(), static_cast<int>(buf.size()), 4);
    Huff_Decompress(&pastCursize, kOffset);
    CHECK(pastCursize.cursize == 4);

    msg_t pastMaxsize = MakeMsg(buf.data(), kOffset - 1, kOffset + 1);
    Huff_Decompress(&pastMaxsize, kOffset);
    CHECK(pastMaxsize.cursize == kOffset + 1);
}

static void TestTruncatedPacketDoesNotLeakStack()
{
    constexpr int     kOffset = 13;
    std::vector<byte> buf(8192, 0x5A);

    // Case A: header claims 4096 bytes, no payload bytes follow.
    buf[kOffset]     = 0x10;
    buf[kOffset + 1] = 0x00;
    msg_t msgA       = MakeMsg(buf.data(), static_cast<int>(buf.size()), kOffset + 2);
    PoisonStack();
    Huff_Decompress(&msgA, kOffset);
    CHECK(msgA.cursize == kOffset);
    for (size_t i = kOffset + 2; i < buf.size(); ++i) {
        CHECK(buf[i] == 0x5A);
    }

    // Case B: header claims 4096 bytes, only 1 raw NYT literal byte ('X' = 0x58) follows.
    // On an empty adaptive Huffman tree, NYT has a 0-bit prefix code, so the first symbol
    // is stored directly in bits 16..23 (MSB-first within the Huffman stream, LSB-first per byte).
    std::fill(buf.begin(), buf.end(), 0x5A);
    buf[kOffset]     = 0x10;
    buf[kOffset + 1] = 0x00;
    buf[kOffset + 2] = 0x1A; // 0x58 bit-reversed so Huff_getBit reads 0,1,0,1,1,0,0,0
    msg_t msgB       = MakeMsg(buf.data(), static_cast<int>(buf.size()), kOffset + 3);
    PoisonStack();
    Huff_Decompress(&msgB, kOffset);
    CHECK(msgB.cursize == kOffset + 1);
    CHECK(buf[kOffset] == 'X');
    for (size_t i = kOffset + 3; i < buf.size(); ++i) {
        CHECK(buf[i] == 0x5A);
    }
}

static void TestTruncationSweepWithForgedLength()
{
    constexpr int kOffset = 13;
    const char   *payload = "ABCDEFGHIJKLMNOPQRST";
    const int     payloadLen = static_cast<int>(std::strlen(payload));

    std::vector<byte> compressed(4096, 0);
    std::memcpy(compressed.data() + kOffset, payload, payloadLen);
    msg_t compMsg = MakeMsg(compressed.data(), static_cast<int>(compressed.size()), kOffset + payloadLen);
    Huff_Compress(&compMsg, kOffset);
    const int compressedLen = compMsg.cursize - kOffset;
    CHECK(compressedLen > 2);

    // Forge the maximum possible uncompressed length header (65535).
    compressed[kOffset]     = 0xFF;
    compressed[kOffset + 1] = 0xFF;

    for (int len = 0; len <= compressedLen; ++len) {
        std::vector<byte> buf(65536 + kOffset + 64, 0x5A);
        std::memcpy(buf.data(), compressed.data(), kOffset + len);
        msg_t msg = MakeMsg(buf.data(), kOffset + 65536, kOffset + len);

        PoisonStack();
        Huff_Decompress(&msg, kOffset);

        CHECK(msg.cursize >= kOffset);
        CHECK(msg.cursize <= msg.maxsize);
        // Verify no bytes beyond the decoded output were overwritten past the input.
        const size_t untouchedStart = static_cast<size_t>(msg.cursize > kOffset + len ? msg.cursize : kOffset + len);
        for (size_t i = untouchedStart; i < buf.size(); ++i) {
            CHECK(buf[i] == 0x5A);
        }
        // Payload is strictly ASCII (< 0x80), so poisoned 0xA5 stack bytes must never appear.
        for (int i = kOffset; i < msg.cursize; ++i) {
            CHECK(buf[i] != 0xA5);
        }
    }
}

static void TestHeaderExceedsMaxsizeClamped()
{
    constexpr int kOffset = 13;
    constexpr int kMaxSize = kOffset + 8;
    const char   *payload = "0123456789ABCDEF0123456789ABCDEF";
    const int     payloadLen = static_cast<int>(std::strlen(payload));

    std::vector<byte> compressed(256, 0);
    std::memcpy(compressed.data() + kOffset, payload, payloadLen);
    msg_t compMsg = MakeMsg(compressed.data(), static_cast<int>(compressed.size()), kOffset + payloadLen);
    Huff_Compress(&compMsg, kOffset);

    std::vector<byte> buf(kMaxSize + 16, 0xCC);
    std::memcpy(buf.data(), compressed.data(), kMaxSize);
    msg_t msg = MakeMsg(buf.data(), kMaxSize, kMaxSize);
    Huff_Decompress(&msg, kOffset);

    CHECK(msg.cursize >= kOffset && msg.cursize <= kMaxSize);
    for (size_t i = kMaxSize; i < buf.size(); ++i) {
        CHECK(buf[i] == 0xCC);
    }
}

int main()
{
    TestRoundTripAtOffset13();
    TestBoundarySizesAndOffsets();
    TestTruncatedPacketDoesNotLeakStack();
    TestTruncationSweepWithForgedLength();
    TestHeaderExceedsMaxsizeClamped();

    std::printf("test_huffman passed\n");
    return 0;
}
