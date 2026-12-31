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

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "../code/qcommon/q_shared.h"
#include "../code/qcommon/qcommon.h"
#include "../code/server/sv_namefilter.h"

static std::map<std::string, xcommand_t> commands;
static std::vector<std::string> args;
static std::map<std::string, std::string> files;
static std::map<std::string, cvar_t> cvars;
static std::string path, output;
static bool randomAvailable = true, writable = true;

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Name filter check failed at line %d\n", __LINE__); \
    std::exit(1); \
} } while (0)

// Exercise the real commands, file format, and q_shared info parsing with
// deterministic engine services. No user config files or game assets needed.
extern "C" {
void Cmd_AddCommand(const char *name, xcommand_t callback)
{
    commands[name] = callback;
}

int Cmd_Argc() { return static_cast<int>(args.size()); }
char *Cmd_Argv(int i) { return i < Cmd_Argc() ? args[i].data() : const_cast<char *>(""); }

void QDECL Com_Printf(const char *format, ...)
{
    char message[2048];
    va_list ap;
    va_start(ap, format);
    vsnprintf(message, sizeof(message), format, ap);
    va_end(ap);
    output += message;
}

void QDECL Com_DPrintf(const char *, ...) {}
void QDECL Com_Error(int, const char *, ...) { std::abort(); }

cvar_t *Cvar_Get(const char *name, const char *value, int)
{
    cvar_t &var = cvars[name];
    if (!var.string) {
        var.string = const_cast<char *>(value);
    }
    return &var;
}

qboolean Sys_RandomBytes(byte *bytes, int len)
{
    for (int i = 0; i < len; ++i) {
        bytes[i] = static_cast<byte>(i);
    }
    return randomAvailable ? qtrue : qfalse;
}

qboolean Com_SanitizeName(const char *raw, char *name, size_t size)
{
    while (*raw == ' ') {
        ++raw;
    }
    Q_strncpyz(name, raw, size);
    size_t n = strlen(name);
    while (n && name[n - 1] == ' ') {
        name[--n] = '\0';
    }
    return qfalse;
}

const char *FS_GetCurrentGameDir() { return "main"; }

long FS_BaseDir_FOpenFileRead(const char *filename, fileHandle_t *file)
{
    path = filename;
    *file = files.count(path) ? 1 : 0;
    return *file ? static_cast<long>(files[path].size()) : -1;
}

fileHandle_t FS_BaseDir_FOpenFileWrite_HomeConfig(const char *filename)
{
    if (!writable) {
        return 0;
    }
    path = filename;
    files[path].clear();
    return 1;
}

size_t FS_Read(void *buf, size_t length, fileHandle_t)
{
    CHECK(length <= files[path].size());
    memcpy(buf, files[path].data(), length);
    return length;
}

size_t FS_Write(const void *buf, size_t length, fileHandle_t)
{
    files[path].append(static_cast<const char *>(buf), length);
    return length;
}

void FS_FCloseFile(fileHandle_t) {}
}

static std::string Run(std::vector<std::string> command)
{
    args = command;
    output.clear();
    CHECK(commands.count(args[0]));
    commands.at(args[0])();
    return output;
}

static void CheckInfo(std::string input, bool allowed, std::string expected, const char *previous = nullptr)
{
    char info[MAX_INFO_STRING];
    CHECK(input.size() < sizeof(info));
    Q_strncpyz(info, input.c_str(), sizeof(info));
    const char *error = SV_NameFilterCheck(info, previous);
    CHECK(allowed == (error == nullptr));
    CHECK(expected == info);
    CHECK(!Q_stristr(info, "cl_namepass"));
}

int main()
{
    SV_NameFilterAddCommands();
    SV_NameFilterInit();
    CHECK(files.empty());
    CheckInfo("\\cl_namepass\\secret\\name\\Guest\\rate\\5000\\CL_NAMEPASS\\other", true,
              "\\name\\Guest\\rate\\5000");
    CheckInfo("\\name\\Guest\\cl_namepass\\\\snaps\\20", true, "\\name\\Guest\\snaps\\20");
    CheckInfo("\\name\\Guest\\cl_namepass\\" + std::string(1024, 'x'), false, "");
    CheckInfo("\\name\\Guest\\cl_namepass", false, "");
    char overrideInfo[] = "\\name\\Bot\\CL_NAMEPASS\\unused\\cl_namepass\\unused";
    SV_StripNamePassword(overrideInfo);
    CHECK(!strcmp(overrideInfo, "\\name\\Bot"));

    const std::string banPath = "main/namefilter.cfg";
    const std::string protPath = "main/protectednamefilter.cfg";
    Run({"banname", "Exact Name"});
    Run({"banname", "word", "1"});
    CHECK(files.at(banPath) == "Exact Name\nword ~any\n");
    CheckInfo("\\name\\EXACT NAME\\cl_namepass\\secret", false, "\\name\\EXACT NAME");
    CheckInfo("\\name\\Exact Name 2", true, "\\name\\Exact Name 2");
    CheckInfo("\\name\\AwoRDx", false, "\\name\\AwoRDx");
    CheckInfo("\\name\\ Exact Name ", false, "\\name\\ Exact Name ");
    files[banPath] = "// ignored\r\n  Exact Name // comment\r\nWORD ~AnY";
    Run({"rehashnames"});
    CheckInfo("\\name\\ignored", true, "\\name\\ignored");
    CheckInfo("\\name\\exact name", false, "\\name\\exact name");
    CheckInfo("\\name\\password", false, "\\name\\password");
    Run({"unbanname", "wOrD"});
    CheckInfo("\\name\\password", true, "\\name\\password");

    // Independent SHA-256 vectors for salt bytes 00..0f and 1, 2, 3 padded blocks.
    const std::string prefix = "sha256$000102030405060708090a0b0c0d0e0f$";
    const std::string first = prefix + "653cb4566a3302cac02d96c1c3ea3c4c516840bf90f695655b4f9b40d59ae83f Admin One\n";
    CHECK(Run({"protname", "Admin One", "OnlyForTest"}).find("OnlyForTest") == std::string::npos);
    CHECK(files.at(protPath) == first);
    files[protPath] = "// header\nAdmin OnlyForTest\nsha256$invalid$hash Guest\n" + first.substr(0, first.size() - 1) + " // ok";
    CHECK(Run({"rehashnames"}).find("OnlyForTest") == std::string::npos);
    const auto listed = Run({"listprotnames"});
    CHECK(listed.find("Admin One") != std::string::npos && listed.find("OnlyForTest") == std::string::npos);
    CHECK(listed.find("653cb456") == std::string::npos && listed.find("00010203") == std::string::npos);
    CheckInfo("\\name\\Guest", true, "\\name\\Guest");
    CheckInfo("\\name\\ADMIN ONE", false, "\\name\\ADMIN ONE");
    CheckInfo("\\name\\ADMIN ONE\\cl_namepass\\onlyfortest", false, "\\name\\ADMIN ONE");
    CheckInfo("\\name\\ADMIN ONE\\Cl_NamePass\\OnlyForTest\\snaps\\20", true, "\\name\\ADMIN ONE\\snaps\\20");
    CheckInfo("\\name\\Admin One\\cl_namepass\\OnlyForTest\\cl_namepass\\bad", false, "\\name\\Admin One");
    CheckInfo("\\name\\Admin One", false, "\\name\\Admin One", "\\name\\Guest");
    CheckInfo("\\name\\Admin One\\rate\\5000", true, "\\name\\Admin One\\rate\\5000", "\\name\\Admin One");
    CheckInfo("\\name\\Admin One 2", true, "\\name\\Admin One 2");

    Run({"protname", "Admin One", std::string(40, 'a')});
    CHECK(files.at(protPath) == prefix + "ec4527fc8724695c2cf575ba8c659786b997bd598f08c847ea4661c6824ba5ed Admin One\n");
    Run({"protname", "Admin One", std::string(128, 'a')});
    CHECK(files.at(protPath) == prefix + "177b4d3949ff116a2fc88a55a98d7ebb06626e3c90d4d23c738338381b85fbf9 Admin One\n");
    CheckInfo("\\name\\Admin One\\cl_namepass\\" + std::string(128, 'a'), true, "\\name\\Admin One");
    CheckInfo("\\name\\Admin One\\cl_namepass\\" + std::string(129, 'a'), false, "\\name\\Admin One");
    randomAvailable = false;
    Run({"protname", "Admin One", "replacement"});
    CheckInfo("\\name\\Admin One\\cl_namepass\\replacement", false, "\\name\\Admin One");
    randomAvailable = true;
    writable = false;
    Run({"unprotname", "Admin One"});
    CheckInfo("\\name\\Admin One", false, "\\name\\Admin One");
    writable = true;
    Run({"unprotname", "ADMIN ONE"});
    CHECK(files.at(protPath).empty());
    Run({"rehashnames"});
    CheckInfo("\\name\\Admin One", true, "\\name\\Admin One");

    char custom[] = "custom.cfg";
    cvars["sv_nameBanFile"].string = custom;
    cvars["sv_nameBanFile"].modified = qtrue;
    for (int i = 1; i <= 400; ++i) {
        files["main/custom.cfg"] += "Player " + std::to_string(i) + "\n";
    }
    CHECK(Run({"listnames"}).find("Player 21") == std::string::npos);
    CHECK(Run({"listnames", "2"}).find("Player 21") != std::string::npos);
    CHECK(Run({"listnames", "20"}).find("Player 400") != std::string::npos);
    for (const char *invalid : {"0", "21", "1abc", "-1"}) {
        CHECK(Run({"listprotnames", invalid}).find("Usage") != std::string::npos);
    }
    CheckInfo("\\name\\Exact Name", true, "\\name\\Exact Name");
    CheckInfo("\\name\\player 400", false, "\\name\\player 400");
    Run({"unbanname", "player 400"});
    Run({"rehashnames"});
    CheckInfo("\\name\\player 400", true, "\\name\\player 400");
    return 0;
}
