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
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <string>
#include <vector>

#include "../code/server/server.h"
#include "../code/server/sv_admin_hash.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

// Exercise the actual server module with deterministic engine boundaries.
static client_t clients[9];
static client_t *recipient;
static game_export_t gameExports;
static int now, rights, kicked = -1;
static std::map<std::string, xcommand_t> commands;
static std::vector<std::string> tokens;
static std::string raw, reply, queued, setting, serverLog, allServerLog;
static char filename[] = "admins.cfg";
static char homeRoot[] = "test_sv_admin_home";
static char baseRoot[] = "test_sv_admin_base";
static const std::string homePath = "test_sv_admin_home/main/admins.cfg";
static const std::string basePath = "test_sv_admin_base/main/admins.cfg";
static const std::string legacyPath = "test_sv_admin_home/main/admins.ini";
static cvar_t adminConfig;

static void AppendLog(const char *fmt, va_list ap)
{
    char text[1024];
    Q_vsnprintf(text, sizeof(text), fmt, ap);
    serverLog += text;
    allServerLog += text;
}

extern "C" {
serverStatic_t svs;
server_t sv;
game_export_t *ge = &gameExports;
serverBan_t serverBans[SERVER_MAXBANS];
int serverBansCount;

void QDECL Com_Printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    AppendLog(fmt, ap);
    va_end(ap);
}

void QDECL Com_DPrintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    AppendLog(fmt, ap);
    va_end(ap);
}

void QDECL Com_DPrintf2(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    AppendLog(fmt, ap);
    va_end(ap);
}

void QDECL Com_Error(int, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    AppendLog(fmt, ap);
    va_end(ap);
    std::exit(EXIT_FAILURE);
}

cvar_t *Cvar_Get(const char *name, const char *value, int)
{
    CHECK(!strcmp(name, "sv_adminFile") && !strcmp(value, "admins.cfg"));
    adminConfig.string = filename;
    return &adminConfig;
}

char *Cvar_VariableString(const char *name)
{
    return !strcmp(name, "fs_basepath") ? baseRoot : homeRoot;
}
const char *FS_GetCurrentGameDir() { return "main"; }
char *FS_BuildOSPath(const char *base, const char *game, const char *qpath)
{
    static char out[2][MAX_OSPATH];
    static int toggle;
    toggle ^= 1;
    Com_sprintf(out[toggle], sizeof(out[toggle]), "%s/%s/%s", base, game, qpath);
    return out[toggle];
}
qboolean FS_CreatePath(const char *path)
{
    std::error_code ec;
    auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        return ec ? qtrue : qfalse;
    }
    return qfalse;
}
void Cmd_AddCommand(const char *name, xcommand_t fn) { commands[name] = fn; }
int Sys_Milliseconds() { return now; }
qboolean Sys_RandomBytes(byte *data, int n)
{
    for (int i = 0; i < n; ++i) data[i] = (byte)i;
    return qtrue;
}
void Cmd_TokenizeString(const char *s)
{
    raw = s;
    tokens.clear();
    const char *p = raw.c_str();
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
        if (!*p) break;
        std::string word;
        if (*p == '"') {
            ++p;
            while (*p && *p != '"') word.push_back(*p++);
            if (*p == '"') ++p;
        } else {
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') word.push_back(*p++);
        }
        tokens.push_back(word);
    }
}
int Cmd_Argc() { return (int)tokens.size(); }
char *Cmd_Cmd() { return raw.data(); }
char *Cmd_Argv(int i) { static char empty[] = ""; return i < Cmd_Argc() ? tokens[i].data() : empty; }
char *Cmd_ArgsFrom(int i)
{
    static std::string args;
    args.clear();
    for (; i < Cmd_Argc(); ++i) {
        if (!args.empty()) args += " ";
        args += tokens[i];
    }
    return args.data();
}
void Cbuf_AddText(const char *s) { queued = s; }
void Cmd_ExecuteString(const char *s) { queued = s; }
qboolean Com_SanitizeName(const char *in, char *out, size_t len)
{
    Q_strncpyz(out, in, (int)len);
    return qfalse;
}
void Cvar_Set(const char *name, const char *value) { setting = std::string(name) + "=" + value; }
void Cvar_SetLatched(const char *name, const char *value) { Cvar_Set(name, value); }
qboolean SV_GameCommand()
{
    CHECK(tokens.size() == 3 && tokens[0] == "sv_setadminrights");
    if (tokens[1] == "0") rights = atoi(Cmd_Argv(2));
    return qtrue;
}
void QDECL SV_SendServerCommand(client_t *cl, const char *fmt, ...)
{
    recipient = cl;
    char message[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
    reply = message;
}
void SV_DropClient(client_t *cl, const char *) { kicked = (int)(cl - clients); }
void SV_KickClientForReason(client_t *cl, const char *reason) { SV_DropClient(cl, reason); }
const char *NET_AdrToString(netadr_t) { return "192.0.2.1"; }
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b)
{
    return !memcmp(a.ip, b.ip, sizeof(a.ip)) ? qtrue : qfalse;
}
}

static void Console(const char *s)
{
    Cmd_TokenizeString(s);
    commands.at(tokens[0])();
}

static bool Client(const std::string& s, int slot = 0, bool ok = true)
{
    recipient = nullptr;
    reply.clear();
    queued.clear();
    setting.clear();
    kicked = -1;
    Cmd_TokenizeString(s.c_str());
    return SV_AdminClientCommand(&clients[slot], ok);
}

static void Hashes()
{
    const std::string longPassword(120, 'a');
    struct Vector { const char *password; unsigned rounds; const char *expected; };
    const Vector vectors[] = {
        {"password", 1, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b"},
        {"password", 2, "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43"},
        {"password", 4096, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a"},
        {longPassword.c_str(), 100, "38a7aa2d173660804e5cd0d82b7bf178afbb115f52b69bf6f3519193a407965f"}
    };
    for (const auto& v : vectors) {
        adminHash_t job;
        SV_AdminHashStart(&job, v.password, (const byte *)"salt", 4, v.rounds);
        while (job.remaining) SV_AdminHashStep(&job, 13);
        byte expected[32];
        for (int i = 0; i < 32; ++i) {
            expected[i] = (byte)strtoul(std::string(v.expected + i * 2, 2).c_str(), nullptr, 16);
        }
        CHECK(SV_AdminDigestEqual(job.digest, expected));
        // Exercise every differing byte, including the first and last. Timing
        // thresholds would make this test machine-dependent.
        for (auto& b : expected) {
            b ^= 1;
            CHECK(!SV_AdminDigestEqual(job.digest, expected));
            b ^= 1;
        }
    }
}

static void Permissions()
{
    const std::map<std::string, int> masks = {
        {"ad_protname", 1}, {"ad_unprotname", 1}, {"ad_listprotnames", 1}, {"ad_map", 2},
        {"ad_restart", 4}, {"ad_gametype", 8}, {"ad_fraglimit", 16}, {"ad_timelimit", 16},
        {"ad_kick", 32}, {"ad_kickr", 32}, {"ad_clientkick", 32}, {"ad_clientkickr", 32},
        {"ad_banip", 128}, {"ad_banipr", 128}, {"ad_banid", 128}, {"ad_banidr", 128},
        {"ad_banname", 128}, {"ad_listips", 384}, {"ad_listnames", 384}, {"ad_unbanip", 256},
        {"ad_unbanname", 256}, {"ad_chatfilteradd", 512}, {"ad_chatfilterremove", 512},
        {"ad_listchatfilter", 512}, {"ad_dischat", 512}, {"ad_listadmins", 2048}, {"ad_rcon", 4096},
        {"ad_status", ACCESSLEVEL_MAX}
    };
    CHECK(ACCESSLEVEL_MAX == 16383 && ACCESSLEVEL_BADCMD == 64 && ACCESSLEVEL_ADMINPROCMD == 1024);
    for (const auto& [cmd, mask] : masks) {
        CHECK(!SV_AdminAllowed(cmd.c_str(), 0));
        CHECK(SV_AdminAllowed(cmd.c_str(), ACCESSLEVEL_MAX));
        for (int bit = 1; bit <= ACCESSLEVEL_MAX; bit <<= 1) {
            CHECK(SV_AdminAllowed(cmd.c_str(), bit) == !!(mask & bit));
        }
    }
    CHECK(!SV_AdminAllowed("ad_unknown", ACCESSLEVEL_MAX));
}

static const std::string entry =
    "login=mod hash=pbkdf2_sha256:100000:000102030405060708090a0b0c0d0e0f:"
    "a20061acb94e8a8d2c0c52a898f8e8c604dccef7306c5180d9b2f85a91581452 access=";

static void ClearLog()
{
    serverLog.clear();
}

static void ResetDirs()
{
    std::filesystem::remove_all(homeRoot);
    std::filesystem::remove_all(baseRoot);
    std::filesystem::create_directories("test_sv_admin_home/main");
    std::filesystem::create_directories("test_sv_admin_base/main");
}

static void WriteFile(const std::string& path, const std::string& data)
{
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << data;
}

static void Load(const std::string& data)
{
    std::filesystem::remove(basePath);
    WriteFile(homePath, data);
    Console("sv_admin_reload");
}

static void ConfigLookupAndFeedback()
{
    ResetDirs();
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("not found") != std::string::npos);
    CHECK(serverLog.find("sv_admin_add") != std::string::npos);

    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    CHECK(!*Cmd_Argv(2) && !*Cmd_Cmd() && !rights);
    CHECK(Client("ad_kick other") && reply.find("disabled") != std::string::npos && kicked == -1);
    CHECK(Client("ad_login mod fixture", 0, false) && reply.empty() && !*Cmd_Argv(2) && !*Cmd_Cmd());
    clients[0].state = CS_PRIMED;
    CHECK(Client("ad_login mod fixture") && reply.empty() && !*Cmd_Argv(2) && !*Cmd_Cmd());
    clients[0].state = CS_ACTIVE;

    WriteFile(legacyPath, "login=mod password=fixture rights=16383\n");
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("Found legacy Reborn") != std::string::npos);
    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos && !rights);
    std::filesystem::remove(legacyPath);

    WriteFile(homePath, "login=mod password=fixture access=32\n");
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("plaintext") != std::string::npos);
    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos && !rights);
    ClearLog();
    Console("sv_admin_add owner temporary-fixture 38");
    CHECK(serverLog.find("Cannot edit plaintext") != std::string::npos);
    CHECK(serverLog.find("sv_admin_import") != std::string::npos);
    {
        std::ifstream file(homePath);
        std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(contents.find("password=") != std::string::npos);
    }

    std::filesystem::remove(homePath);
    WriteFile(basePath, entry + "32\n");
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("Loaded 1 server admin account") != std::string::npos);

    Console("sv_admin_add owner temporary-fixture 38");
    {
        std::ifstream homeFile(homePath), baseFile(basePath);
        std::string line;
        int homeLines = 0, baseLines = 0;
        while (std::getline(homeFile, line)) {
            if (!line.empty()) ++homeLines;
        }
        while (std::getline(baseFile, line)) {
            if (!line.empty()) ++baseLines;
        }
        CHECK(homeLines == 2 && baseLines == 1);
    }

    WriteFile(homePath, entry + "4\n");
    ClearLog();
    Console("sv_admin_reload");
    now += 60000;
    CHECK(!SV_AdminIdle(50));
    CHECK(Client("ad_login mod fixture") && reply.find("Checking") != std::string::npos);
    CHECK(!SV_AdminIdle(1));
    CHECK(SV_AdminIdle(50));
    // The test clock is fixed, so the idle slice stops before the final batch.
    CHECK(!SV_AdminIdle(50) && !rights);
    SV_AdminFrame();
    CHECK(rights == 4);
    Console("sv_admin_del mod");
    CHECK(std::filesystem::exists(homePath) && std::filesystem::file_size(homePath) == 0);
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("has no accounts") != std::string::npos);
    now += 60000;
}

static void Sessions()
{
    ResetDirs();
    ClearLog();
    Console("sv_admin_reload");
    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    CHECK(!Client("say ordinary"));
    CHECK(Client("dmmessage 0 ad_login mod fixture") && reply.find("fixture") == std::string::npos);
    CHECK(Client("sv_setadminrights 0 16383") && !rights);
    CHECK(Client("sv_admin_add root test 16383") && !rights);
    char info[] = "\\name\\Plain\\ad_login\\one\\AD_LOGIN\\two\\ad_password\\private";
    SV_AdminStripUserinfo(info);
    CHECK(!strcmp(info, "\\name\\Plain"));

    for (auto suffix : std::vector<std::string>{"0", "-1", "16384", "32junk", "32 extra", "32\n" + entry + "16"}) {
        Load(entry + suffix);
        CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    }
    for (auto bad : {"1000001", "99999", "1234x"}) {
        auto malformed = entry + "32";
        malformed.replace(malformed.find("100000"), 6, bad);
        Load(malformed);
        CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    }
    Load(entry.substr(0, entry.find(" access=") - 1) + " access=32");
    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    Load(entry + "32\n" + std::string(256, '#'));
    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    Load("login=mod password=plaintext access=32");
    CHECK(Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
    Load("# comment\r\n" + entry + "32\r\n");
    CHECK(Client("ad_login mod fixture", 0, false) && reply.empty());
    for (int i = 0; i < 6; ++i) {
        CHECK(Client("ad_login") && reply.find("Usage:") != std::string::npos);
    }
    CHECK(Client("ad_login mod fixture"));
    CHECK(SV_AdminIdle(50));
    SV_AdminReset(clients);
    SV_AdminFrame();
    CHECK(!rights);
    ClearLog();
    for (int i = 0; i < 4; ++i) {
        CHECK(Client(i == 0 ? "ad_login unknown fixture" : "ad_login mod wrong"));
        SV_AdminFrame();
        CHECK(reply.find("Invalid login") != std::string::npos && !rights);
    }
    CHECK(serverLog.find("failed login attempt") != std::string::npos);
    SV_AdminReset(clients);
    ++clients[0].netchan.remoteAddress.port;
    CHECK(Client("ad_login mod fixture") && reply.find("Too many") != std::string::npos);
    clients[1].netchan.remoteAddress.ip[3] = 2;
    CHECK(Client("ad_login mod fixture", 1) && reply.find("Checking") != std::string::npos);
    CHECK(SV_AdminIdle(50));
    Console("sv_admin_reload");
    SV_AdminFrame();
    CHECK(Client("ad_clientkick 0", 1) && kicked == -1);
    now += 60000;
    ClearLog();
    strcpy(clients[0].lastClientCommandString, "AD_LOGIN MOD fixture");
    CHECK(Client("AD_LOGIN MOD fixture"));
    CHECK(!clients[0].lastClientCommandString[0] && !*Cmd_Argv(2) && !*Cmd_Cmd());
    SV_AdminFrame();
    CHECK(rights == 32);
    CHECK(serverLog.find("logged in as 'mod'") != std::string::npos);
    CHECK(Client("ad_map dm/mohdm1") && queued.empty() && reply.find("denied") != std::string::npos);
    CHECK(Client("ad_clientkickr 1 bad;quit") && kicked == -1);
    CHECK(Client("ad_clientkick 1") && kicked == 1);
    CHECK(Client("ad_logout") && rights == 0);
    CHECK(serverLog.find("logged out") != std::string::npos);
    CHECK(Client("ad_clientkick 1") && kicked == -1);
    Client("ad_login mod fixture");
    SV_AdminFrame();
    CHECK(rights == 32);
    SV_AdminReset(clients);
    CHECK(!rights && Client("ad_clientkick 1") && kicked == -1);
}

static void Dispatch()
{
    Load(entry + "16383");
    Client("ad_login mod fixture");
    SV_AdminFrame();
    CHECK(rights == ACCESSLEVEL_MAX);
    for (auto bad : {"ad_map ../cfg", "ad_map dm/test;quit", "ad_restart extra", "ad_gametype 0",
                     "ad_fraglimit -1", "ad_timelimit 2147483648", "ad_kickr other", "ad_clientkick 1x",
                     "ad_banip example.org", "ad_banid 1;quit", "ad_unbanip 1", "ad_rcon say test\nquit"}) {
        CHECK(Client(bad) && queued.empty() && setting.empty() && kicked == -1);
        CHECK(reply.find("Invalid") != std::string::npos);
    }
    CHECK(Client("ad_map dm/mohdm1") && queued == "map dm/mohdm1\n");
    CHECK(Client("ad_restart") && queued == "restart\n");
    CHECK(Client("ad_gametype 2") && setting == "g_gametype=2");
    CHECK(Client("ad_fraglimit 10") && setting == "fraglimit=10");
    CHECK(Client("ad_timelimit 12") && setting == "timelimit=12");
    CHECK(Client("ad_kickr other reason") && kicked == 1);
    CHECK(Client("ad_banidr 1 test") && queued == "banaddr 192.0.2.1 test");
    CHECK(Client("ad_unbanip 192.0.2.1") && queued.find("bandel ") == 0);
    CHECK(Client("ad_rcon status") && queued == "status\n");
    CHECK(Client("ad_listadmins") && reply.find("mod") != std::string::npos);
    CHECK(Client("ad_protname other") && kicked == -1 && SV_AdminNameAllowed(nullptr, "other"));
    CHECK(Client("ad_protname Reserved") && !SV_AdminNameAllowed(nullptr, "reserved"));
    CHECK(SV_AdminNameAllowed(clients, "Reserved"));
    CHECK(Client("ad_unprotname Reserved") && SV_AdminNameAllowed(nullptr, "reserved"));
    CHECK(Client("ad_banname other") && kicked == 1 && !SV_AdminNameAllowed(nullptr, "OTHER"));
    CHECK(Client("ad_unbanname other") && SV_AdminNameAllowed(nullptr, "other"));
    CHECK(Client("ad_chatfilteradd test") && Client("dmmessage 0 TEST", 1));
    CHECK(Client("ad_chatfilterremove test") && !Client("dmmessage 0 TEST", 1));
    CHECK(Client("ad_dischat 1") && Client("say hi", 1));
    SV_AdminReset(clients + 1);
    CHECK(!Client("say hi", 1));
    Load("");
    CHECK(!rights && Client("ad_login mod fixture") && reply.find("disabled") != std::string::npos);
}

static void AdminFeedback()
{
    ResetDirs();
    Load(entry + "16383\n");
    now += 60000;
    CHECK(Client("ad_status") && reply.find("denied") != std::string::npos);
    CHECK(Client("ad_login mod fixture"));
    SV_AdminFrame();
    CHECK(rights == ACCESSLEVEL_MAX);
    strcpy(clients[1].name, "other");
    clients[1].ping = 42;
    CHECK(Client("ad_status") && recipient == clients && reply.find("#1 other") != std::string::npos);
    CHECK(reply.find("42") != std::string::npos && reply.find("192.0.2.1") != std::string::npos);
    CHECK(Client("ad_status 0") && reply.find("Invalid") != std::string::npos);
    CHECK(Client("ad_status 2") && reply.find("No entries") != std::string::npos);
    svs.iNumClients = 9;
    strcpy(clients[8].name, "last player");
    CHECK(Client("ad_status") && reply.find("ad_status 2") != std::string::npos);
    CHECK(reply.find("last player") == std::string::npos);
    CHECK(Client("ad_status 2") && reply.find("#8 last player") != std::string::npos);
    svs.iNumClients  = 2;
    clients[1].state = CS_FREE;
    CHECK(Client("ad_status") && reply.find("other") == std::string::npos);
    clients[1].state = CS_ACTIVE;
    CHECK(Client("ad_login mod fixture", 1));
    SV_AdminFrame();
    CHECK(Client("ad_status", 1) && recipient == clients + 1 && reply.find("#1 other") != std::string::npos);

    ClearLog();
    CHECK(Client("ad_rcon sv_admin_add MOD fixture 32"));
    SV_AdminFrame();
    CHECK(reply.find("already exists") != std::string::npos && reply.find("full") == std::string::npos);
    CHECK(recipient == clients && rights == ACCESSLEVEL_MAX && queued.empty());
    CHECK(serverLog.find("already exists") != std::string::npos);
    CHECK(Client("ad_rcon sv_admin_add bad fixture 0") && reply.find("Usage:") != std::string::npos);
    CHECK(!*Cmd_Argv(3) && !*Cmd_Cmd() && rights == ACCESSLEVEL_MAX);

    CHECK(Client("ad_rcon sv_admin_add \"New Mod\" \"temporary fixture\" 32"));
    CHECK(queued.empty() && !*Cmd_Argv(3) && !*Cmd_Cmd());
    SV_AdminFrame();
    CHECK(recipient == clients && reply.find("New Mod added") != std::string::npos);
    CHECK(reply.find("fixture") == std::string::npos && reply.find("ad_login") != std::string::npos && !rights);
    CHECK(Client("ad_status") && reply.find("denied") != std::string::npos);
    CHECK(Client("ad_status", 1) && reply.find("denied") != std::string::npos);
    Console("sv_admin_reload");
    CHECK(Client("ad_login \"New Mod\" \"temporary fixture\""));
    SV_AdminFrame();
    CHECK(rights == 32);
    CHECK(Client("ad_status") && reply.find("#1 other") != std::string::npos);
    CHECK(reply.find("192.0.2.1") == std::string::npos);
    CHECK(Client("ad_rcon sv_admin_add forbidden fixture 32") && reply.find("denied") != std::string::npos);
    CHECK(queued.empty() && !*Cmd_Argv(3) && !*Cmd_Cmd());
    ClearLog();
    Console("sv_admin_add MOD fixture 1");
    CHECK(rights == 32 && serverLog.find("already exists") != std::string::npos);
    CHECK(serverLog.find("full") == std::string::npos);
    CHECK(Client("ad_logout"));
    CHECK(Client("ad_login mod fixture"));
    SV_AdminFrame();
    CHECK(rights == ACCESSLEVEL_MAX);
    CHECK(Client("ad_rcon sv_admin_del \"New Mod\""));
    CHECK(!rights && reply.find("New Mod deleted") != std::string::npos && recipient == clients);

    std::string full;
    for (int i = 0; i < 64; ++i) {
        full += "login=user" + std::to_string(i) + entry.substr(entry.find(" hash=")) + "4096\n";
    }
    Load(full);
    ClearLog();
    Console("sv_admin_add extra fixture 32");
    CHECK(serverLog.find("full") != std::string::npos && serverLog.find("already exists") == std::string::npos);
    now += 60000;
    CHECK(Client("ad_login user1 fixture"));
    SV_AdminFrame();
    CHECK(Client("ad_rcon sv_admin_add extra fixture 32"));
    SV_AdminFrame();
    CHECK(reply.find("full") != std::string::npos && rights == ACCESSLEVEL_RCON);
    CHECK(Client("ad_rcon sv_admin_add USER1 fixture 32"));
    SV_AdminFrame();
    CHECK(reply.find("already exists") != std::string::npos && rights == ACCESSLEVEL_RCON);
    Load("");
}

static void PendingEdits()
{
    const std::string original = entry + "4096\n";
    Load(original);
    now += 60000;
    auto start = []
    {
        CHECK(Client("ad_login mod fixture"));
        SV_AdminFrame();
        CHECK(rights == ACCESSLEVEL_RCON);
        CHECK(Client("ad_rcon sv_admin_add pending fixture 38"));
        CHECK(reply.find("Creating") != std::string::npos && queued.empty());
    };
    auto contents = []
    {
        std::ifstream file(homePath, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };
    start();
    CHECK(Client("ad_rcon sv_admin_add second fixture 32") && reply.find("already being created") != std::string::npos);
    CHECK(SV_AdminIdle(50) && contents() == original);
    SV_AdminReset(clients);
    SV_AdminFrame();
    CHECK(!rights && contents() == original);
    start();
    CHECK(Client("ad_logout"));
    SV_AdminFrame();
    CHECK(!rights && contents() == original);
    start();
    Console("sv_admin_reload");
    SV_AdminFrame();
    CHECK(!rights && contents() == original);
    start();
    WriteFile(homePath + ".tmp", "busy");
    SV_AdminFrame();
    CHECK(rights == ACCESSLEVEL_RCON && reply.find("Failed to save") != std::string::npos && contents() == original);
    std::filesystem::remove(homePath + ".tmp");
    CHECK(Client("ad_rcon sv_admin_add pending fixture 38"));
    // The operator changed our rights on disk while the hash was in flight.
    WriteFile(homePath, entry + "32\n");
    SV_AdminFrame();
    CHECK(!rights && reply.find("accounts changed") != std::string::npos && contents() == entry + "32\n");
    Load("");
}

static void Persistence()
{
    Console("sv_admin_add owner temporary-fixture 38");
    std::ifstream file(homePath);
    std::string line;
    std::getline(file, line);
    file.close();
    CHECK(line.find("login=owner hash=pbkdf2_sha256:600000:") == 0);
    CHECK(line.find("temporary-fixture") == std::string::npos);
    Console("sv_admin_reload");
    now += 60000;
    Client("ad_login owner temporary-fixture");
    SV_AdminFrame();
    CHECK(rights == 38);
    Console("sv_admin_del owner");
    CHECK(!rights && std::ifstream(homePath).peek() == EOF);
}

static void RebornImportAndLogins()
{
    ResetDirs();
    ClearLog();

    // Reject invalid logins on sv_admin_add.
    for (auto bad : {"bad;login", "bad//login", "bad/*login", "bad\\login", "bad\"login",
                     "\" lead\"", "\"trail \"", "\"bad password=x\"",
                     "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}) {
        ClearLog();
        Console((std::string("sv_admin_add ") + bad + " secret-reborn 38").c_str());
        CHECK(serverLog.find("Usage:") != std::string::npos);
    }

    // rights= alias and UTF-8 BOM on line 1 load cleanly.
    std::string bomEntry = "\xEF\xBB\xBF" + entry;
    bomEntry.replace(bomEntry.find("access="), 7, "rights=");
    Load(bomEntry + "16\r\n");
    now += 60000;
    CHECK(Client("ad_login mod fixture") && reply.find("Checking") != std::string::npos);
    SV_AdminFrame();
    CHECK(rights == 16);

    // Client command path blocks sv_admin_import.
    ResetDirs();
    WriteFile(legacyPath,
        "\xEF\xBB\xBF"
        "login=marko password=TesT1 rights=16383\r\n"
        "login=[NL]Soldier password=TesT2 rights=16383\r\n"
        + entry + "32\r\n");
    CHECK(Client("sv_admin_import admins.ini") && !std::filesystem::exists(homePath));

    // Convert Reborn admins.ini (BOM + CRLF + clan tag + rights= + pre-hashed).
    ClearLog();
    Console("sv_admin_import admins.ini");
    CHECK(serverLog.find("Imported 3 admin accounts") != std::string::npos);
    CHECK(serverLog.find("Remove the plaintext file") != std::string::npos);
    {
        std::ifstream file(homePath);
        std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(contents.find("TesT1") == std::string::npos);
        CHECK(contents.find("TesT2") == std::string::npos);
        CHECK(contents.find("login=[NL]Soldier hash=pbkdf2_sha256:600000:") != std::string::npos);
        CHECK(contents.find("access=16383") != std::string::npos);
    }

    now += 60000;
    CHECK(Client("ad_login [NL]Soldier TesT2") && reply.find("Checking") != std::string::npos);
    SV_AdminFrame();
    CHECK(rights == 16383);

    // Re-running import skips all duplicates.
    ClearLog();
    Console("sv_admin_import admins.ini");
    CHECK(serverLog.find("Imported 0 admin accounts") != std::string::npos);
    CHECK(serverLog.find("3 duplicates skipped") != std::string::npos);

    // Malformed import file fails closed with line number and leaves accounts untouched.
    const std::string badImport = "test_sv_admin_home/main/bad.ini";
    WriteFile(badImport, "login=good password=TesT3 rights=4\nlogin=bad;name password=TesT3 rights=4\n");
    ClearLog();
    Console("sv_admin_import bad.ini");
    CHECK(serverLog.find("Import failed at line 2") != std::string::npos);
    ClearLog();
    Console("sv_admin_list");
    CHECK(serverLog.find("3 server admin accounts.") != std::string::npos);
    std::filesystem::remove(badImport);

    // In-place conversion of plaintext admins.cfg.
    ResetDirs();
    WriteFile(homePath,
        "login==[M.A.W]=DoubleKill[CL] password=TesT3 rights=16383\r\n");
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("sv_admin_import admins.cfg") != std::string::npos);
    ClearLog();
    Console("sv_admin_import admins.cfg");
    CHECK(serverLog.find("Imported 1 admin account") != std::string::npos);
    CHECK(serverLog.find("Remove the plaintext file") == std::string::npos);
    {
        std::ifstream file(homePath);
        std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(contents.find("TesT3") == std::string::npos);
        CHECK(contents.find("hash=pbkdf2_sha256:600000:") != std::string::npos);
    }
    now += 60000;
    CHECK(Client("ad_login =[M.A.W]=DoubleKill[CL] TesT3") && reply.find("Checking") != std::string::npos);
    SV_AdminFrame();
    CHECK(rights == 16383);

    // Bare sv_admin_import converts Reborn admins.cfg in place (section header,
    // INI comments, long comment, spaces in login, case-insensitive keys,
    // quoted values, out-of-order keys, # and ; inside password).
    ResetDirs();
    WriteFile(homePath,
        "\xEF\xBB\xBF"
        "[Admins]\r\n"
        "; Reborn header comment\r\n"
        "# " + std::string(300, 'c') + "\r\n"
        "login=->|ClanTag|<- MyName password=TesT4 rights=16383 // owner\r\n"
        "Login==[M.A.W]=DoubleKill[CL] Password=My#Pass;5 Rights=16383\r\n"
        "Rights=38 Password=\"QuotedPass6\" Login=\"[TaG] Player\"\r\n");
    ClearLog();
    Console("sv_admin_reload");
    CHECK(serverLog.find("plaintext") != std::string::npos);
    CHECK(serverLog.find("sv_admin_import admins.cfg") != std::string::npos);
    ClearLog();
    Console("sv_admin_import");
    CHECK(serverLog.find("Imported 3 admin accounts") != std::string::npos);
    CHECK(serverLog.find("Remove the plaintext file") == std::string::npos);
    {
        std::ifstream file(homePath);
        std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(contents.find("TesT4") == std::string::npos);
        CHECK(contents.find("My#Pass;5") == std::string::npos);
        CHECK(contents.find("QuotedPass6") == std::string::npos);
        CHECK(contents.find("login=->|ClanTag|<- MyName hash=pbkdf2_sha256:600000:") != std::string::npos);
        CHECK(contents.find("login=[TaG] Player hash=pbkdf2_sha256:600000:") != std::string::npos);
    }
    now += 60000;
    CHECK(Client("ad_login \"->|ClanTag|<- MyName\" TesT4") && reply.find("Checking") != std::string::npos);
    SV_AdminFrame();
    CHECK(rights == 16383);
    Console("sv_admin_reload");
    now += 60000;
    CHECK(Client("ad_login =[M.A.W]=DoubleKill[CL] My#Pass;5") && reply.find("Checking") != std::string::npos);
    SV_AdminFrame();
    CHECK(rights == 16383);
    Console("sv_admin_reload");
    now += 60000;
    CHECK(Client("ad_login \"[TaG] Player\" QuotedPass6") && reply.find("Checking") != std::string::npos);
    SV_AdminFrame();
    CHECK(rights == 38);

    // Bare sv_admin_import falls back to fs_basepath admins.cfg.
    ResetDirs();
    WriteFile(basePath, "login=baseowner password=TesT7 rights=16383\r\n");
    ClearLog();
    Console("sv_admin_import");
    CHECK(serverLog.find("Imported 1 admin account") != std::string::npos);
    CHECK(serverLog.find("Remove the plaintext file") != std::string::npos);
    CHECK(std::filesystem::exists(homePath));

    // Bare sv_admin_import finds admin.ini when admins.ini is absent.
    ResetDirs();
    WriteFile("test_sv_admin_home/main/admin.ini", "login=altadmin password=TesT8 rights=32\n");
    ClearLog();
    Console("sv_admin_import");
    CHECK(serverLog.find("admin.ini") != std::string::npos);
    CHECK(serverLog.find("Imported 1 admin account") != std::string::npos);

    // Bare sv_admin_import prefers admins.ini over admins.cfg.
    ResetDirs();
    WriteFile(legacyPath, "login=fromini password=TesT9 rights=16\n");
    WriteFile(homePath, "login=fromcfg password=TesT10 rights=32\n");
    ClearLog();
    Console("sv_admin_import");
    CHECK(serverLog.find("Run 'sv_admin_import admins.cfg' first.") != std::string::npos);
    {
        std::ifstream file(homePath);
        std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(contents.find("fromcfg") != std::string::npos);
        CHECK(contents.find("password=TesT10") != std::string::npos);
    }
}

int main()
{
    ResetDirs();
    svs.clients = clients;
    svs.iNumClients = 2;
    sv.state = SS_GAME;
    for (auto& cl : clients) {
        cl.state = CS_ACTIVE;
        cl.netchan.remoteAddress.type = NA_IP;
    }
    strcpy(clients[1].name, "other");
    SV_AdminRegister();
    SV_AdminStartup();
    Hashes();
    Permissions();
    ConfigLookupAndFeedback();
    Sessions();
    Dispatch();
    AdminFeedback();
    PendingEdits();
    Persistence();
    RebornImportAndLogins();
    CHECK(allServerLog.find("fixture") == std::string::npos);
    CHECK(allServerLog.find("temporary-fixture") == std::string::npos);
    CHECK(allServerLog.find("TesT1") == std::string::npos);
    CHECK(allServerLog.find("TesT2") == std::string::npos);
    CHECK(allServerLog.find("TesT3") == std::string::npos);
    CHECK(allServerLog.find("TesT4") == std::string::npos);
    CHECK(allServerLog.find("My#Pass;5") == std::string::npos);
    CHECK(allServerLog.find("QuotedPass6") == std::string::npos);
    CHECK(allServerLog.find("TesT7") == std::string::npos);
    CHECK(allServerLog.find("TesT8") == std::string::npos);
    CHECK(allServerLog.find("TesT9") == std::string::npos);
    CHECK(allServerLog.find("TesT10") == std::string::npos);
    std::filesystem::remove_all(homeRoot);
    std::filesystem::remove_all(baseRoot);
    return 0;
}
