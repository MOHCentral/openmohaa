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

#include "md5.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>

static bool CheckDigest(std::string_view input, const char *expected, std::size_t chunkSize)
{
    md5_state_t state;
    md5_init(&state);

    const auto *bytes  = reinterpret_cast<const md5_byte_t *>(input.data());
    std::size_t offset = 0;
    do {
        const auto count = std::min(chunkSize, input.size() - offset);
        md5_append(&state, bytes + offset, count);
        offset += count;
    } while (offset < input.size());

    md5_byte_t digest[16];
    md5_finish(&state, digest);

    constexpr char digits[]                       = "0123456789abcdef";
    char           actual[2 * sizeof(digest) + 1] = {};
    for (std::size_t i = 0; i < sizeof(digest); ++i) {
        actual[2 * i]     = digits[digest[i] >> 4];
        actual[2 * i + 1] = digits[digest[i] & 15];
    }

    if (std::string_view(actual) == expected) {
        return true;
    }

    std::fprintf(
        stderr,
        "MD5 mismatch for %zu bytes in chunks of %zu. Expected %s, got %s.\n",
        input.size(),
        chunkSize,
        expected,
        actual
    );
    return false;
}

static bool CheckWholeAndIncremental(std::string_view input, const char *expected)
{
    const bool whole       = CheckDigest(input, expected, input.size());
    const bool incremental = CheckDigest(input, expected, 3);
    return whole && incremental;
}

int main()
{
    // RFC 1321 Appendix A.5 and the input reported in issue #928.
    static constexpr char alphanumeric[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    static constexpr char numbers[] =
        "1234567890123456789012345678901234567890"
        "1234567890123456789012345678901234567890";

    constexpr struct {
        std::string_view input;
        const char      *expected;
    } vectors[] = {
        {"",                           "d41d8cd98f00b204e9800998ecf8427e"},
        {"a",                          "0cc175b9c0f1b6a831c399e269772661"},
        {"abc",                        "900150983cd24fb0d6963f7d28e17f72"},
        {"message digest",             "f96b697d7cb7938d525a2f31aaf161d0"},
        {"abcdefghijklmnopqrstuvwxyz", "c3fcd3d76192e4007dfb496cca67e13b"},
        {alphanumeric,                 "d174ab98d277d9f5a5611c2c9f419d9f"},
        {numbers,                      "57edf4a22be3c955ac49da2e2107b67a"},
        {"Test",                       "0cbc6611f5540bd0809a388dc95a615b"},
    };

    // Repeated 'a' bytes around the padding threshold and full-block boundary.
    constexpr struct {
        std::size_t length;
        const char *expected;
    } boundaries[] = {
        {55, "ef1772b6dff9a122358552954ad0df65"},
        {56, "3b0c8ac703f828b04c6c197006d17218"},
        {57, "652b906d60af96844ebd21b674f35e93"},
        {63, "b06521f39153d618550606be297466d5"},
        {64, "014842d480b571495a4a0363793f7367"},
        {65, "c743a45e0d2e6a95cb859adae0248435"},
    };

    bool passed = true;
    for (const auto& vector : vectors) {
        if (!CheckWholeAndIncremental(vector.input, vector.expected)) {
            passed = false;
        }
    }
    for (const auto& boundary : boundaries) {
        if (!CheckWholeAndIncremental(std::string(boundary.length, 'a'), boundary.expected)) {
            passed = false;
        }
    }
    return passed ? 0 : 1;
}
