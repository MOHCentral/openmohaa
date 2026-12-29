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

#include "reborn_scripting.h"
#include "md5.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(condition)                                                                                              \
    do {                                                                                                              \
        if (!(condition)) {                                                                                           \
            std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #condition);                                 \
            std::exit(1);                                                                                             \
        }                                                                                                             \
    } while (false)

namespace
{
std::string contents;
int         reads, frees;

long ReadFile(const char *path, void **buffer, qboolean quiet)
{
    ++reads;
    CHECK(quiet);
    if (!std::strcmp(path, "missing")) {
        *buffer = nullptr;
        return -1;
    }

    CHECK(!std::strcmp(path, "global/example.scr"));
    *buffer = contents.data();
    return static_cast<long>(contents.size());
}

void FreeFile(void *buffer)
{
    CHECK(buffer == contents.data());
    ++frees;
}

void CheckDigest(const std::string& data, const char *expected)
{
    char textHash[reborn::HashSize], fileHash[reborn::HashSize];
    contents = data;
    const int before = reads;
    CHECK(reborn::HashBytes(data.data(), data.size(), textHash, sizeof(textHash)));
    CHECK(reborn::HashFile("global/example.scr", fileHash, sizeof(fileHash), ReadFile, FreeFile));
    CHECK(reads == before + 1 && frees == reads);
    CHECK(!std::memcmp(textHash, expected, sizeof(textHash)));
    CHECK(!std::memcmp(fileHash, expected, sizeof(fileHash)));
}

void TestHashes()
{
    static_assert(sizeof(md5_word_t) == 4);
    // RFC 1321, Appendix A.5, including a full block and a two-block final padding.
    CheckDigest("", "d41d8cd98f00b204e9800998ecf8427e");
    CheckDigest("a", "0cc175b9c0f1b6a831c399e269772661");
    CheckDigest("abc", "900150983cd24fb0d6963f7d28e17f72");
    CheckDigest("message digest", "f96b697d7cb7938d525a2f31aaf161d0");
    CheckDigest("abcdefghijklmnopqrstuvwxyz", "c3fcd3d76192e4007dfb496cca67e13b");
    CheckDigest("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789", "d174ab98d277d9f5a5611c2c9f419d9f");
    CheckDigest("12345678901234567890123456789012345678901234567890123456789012345678901234567890",
                "57edf4a22be3c955ac49da2e2107b67a");
    CheckDigest(std::string("a\0b\xff", 4), "0dd4df5b5be53b9566c53387ec9a7bac");

    char hash[reborn::HashSize] = "unchanged";
    CHECK(!reborn::HashBytes("abc", 3, hash, 32));
    CHECK(!reborn::HashBytes("abc", 3, nullptr, sizeof(hash)));
    CHECK(!reborn::HashFile("global/example.scr", hash, 32, ReadFile, FreeFile));
    CHECK(!std::strcmp(hash, "unchanged"));

    const std::vector<std::string> invalid = {
        "", ".", "..", "../", "../secret", "/etc/passwd", R"(C:\boot.ini)", "C:foo", "a:b", R"(\root)",
        R"(\\share\file)", "foo/../bar", R"(foo\..\bar)", "a/..", "a/..\\b", "foo/", "foo/.", "bad\nname",
        "bad\tname", "bad\x7f", std::string("foo\0bar", 7), std::string(MAX_QPATH, 'a')
    };
    const int before = reads;
    for (const auto& path : invalid) {
        CHECK(!reborn::HashFile(path, hash, sizeof(hash), ReadFile, FreeFile));
    }
    CHECK(reads == before && frees == before);
    CHECK(!reborn::HashFile("missing", hash, sizeof(hash), ReadFile, FreeFile));
    CHECK(reads == before + 1 && frees == before);
}

struct Arguments {
    std::vector<std::string> tokens;

    int NumArgs() const { return static_cast<int>(tokens.size()); }
    std::string GetString(int i) const { return tokens.at(i - 1); }
};

void TestCommands()
{
    CHECK(reborn::ParseKeyId("42") == 42);
    CHECK(reborn::ParseKeyId("-7") == -7);
    CHECK(reborn::ParseKeyId("+001") == 1);
    CHECK(reborn::ParseKeyId("2147483647") == INT_MAX);
    CHECK(reborn::ParseKeyId("-2147483648") == INT_MIN);
    for (auto token : {"", "0", "randomtext", "32x", "4.5", " 2", "+-3", "-", "+", "2147483648", "-2147483649"}) {
        CHECK(reborn::ParseKeyId(token) == 0);
    }

    std::string command, args;
    CHECK(!reborn::ParseServerCommand(Arguments{}, command, args));
    CHECK(!reborn::ParseServerCommand(Arguments{{"", "param"}}, command, args));
    CHECK(reborn::ParseServerCommand(Arguments{{"GetPos", "one two", "three", "4"}}, command, args));
    CHECK(command == "GetPos" && args == "one two three 4");
    CHECK(reborn::ParseServerCommand(Arguments{{"status"}}, command, args));
    CHECK(command == "status" && args.empty());
    CHECK(reborn::ParseServerCommand(Arguments{{"say", "a", "", "b;quit"}}, command, args));
    CHECK(command == "say" && args == "a  b;quit");
}

void TestUnregisterEvent()
{
    struct Registration {
        struct {
            bool set = false;
            void Clear() { set = false; }
        } label;
        bool IsRegistered() const { return label.set; }
    } events[SE_MAX];

    using reborn::UnregisterResult;
    events[SE_DEFAULT].label.set = true; // Invalid names must never index the sentinel.
    events[SE_KEYPRESS].label.set = true;
    CHECK(reborn::UnregisterEvent(EventNameToType("unknown"), events) == UnregisterResult::Invalid);
    CHECK(events[SE_DEFAULT].IsRegistered());
    CHECK(events[SE_KEYPRESS].IsRegistered());
    CHECK(reborn::UnregisterEvent(SE_MAX, events) == UnregisterResult::Invalid);
    for (auto type : {SE_KEYPRESS, SE_SERVERCOMMAND, SE_CHANGETEAM}) {
        events[type].label.set = true;
        CHECK(reborn::UnregisterEvent(type, events) == UnregisterResult::Removed);
        CHECK(!events[type].IsRegistered());
        CHECK(reborn::UnregisterEvent(type, events) == UnregisterResult::NotRegistered);
    }
}

void TestEventNames()
{
    CHECK(EventNameToType("connected") == SE_CONNECTED);
    CHECK(EventNameToType("disconnected") == SE_DISCONNECTED);
    CHECK(EventNameToType("spawn") == SE_SPAWN);
    CHECK(EventNameToType("damage") == SE_DAMAGE);
    CHECK(EventNameToType("kill") == SE_KILL);
    CHECK(EventNameToType("keypress") == SE_KEYPRESS);
    CHECK(EventNameToType("intermission") == SE_INTERMISSION);
    CHECK(EventNameToType("servercommand") == SE_SERVERCOMMAND);
    CHECK(EventNameToType("changeteam") == SE_CHANGETEAM);
    for (auto name : {"", "unknown", "KEYPRESS", "keyp", "scmd", "player_changeTeam"}) {
        CHECK(EventNameToType(name) == SE_DEFAULT);
    }
}
} // namespace

int main()
{
    TestHashes();
    TestCommands();
    TestEventNames();
    TestUnregisterEvent();
    return 0;
}
