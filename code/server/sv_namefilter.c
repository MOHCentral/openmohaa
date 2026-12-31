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

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sv_namefilter.h"

#include <ctype.h>
#include <stdint.h>

#define PAGE_SIZE_NAMES 20
#define NAME_PAGES 20
#define SALT_BYTES 16
#define HASH_BYTES 32
#define MAX_NAME_PASSWORD 128

typedef struct {
    char name[MAX_NAME_LENGTH];
    qboolean substring;
    byte salt[SALT_BYTES];
    byte hash[HASH_BYTES];
} nameRule_t;

typedef struct {
    cvar_t *file;
    nameRule_t rules[PAGE_SIZE_NAMES * NAME_PAGES];
    int count;
} nameList_t;

static nameList_t bans, protectedNames;

static uint32_t RotateRight(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32 - n));
}

// SHA-256 over the binary salt followed by the password bytes. The bounded
// input fits in at most three blocks, including the padding and bit length.
static void HashPassword(const byte *salt, const char *password, byte *digest)
{
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    byte data[((SALT_BYTES + MAX_NAME_PASSWORD + 9 + 63) / 64) * 64] = {0};
    size_t length = SALT_BYTES + strlen(password);
    size_t padded = (length + 9 + 63) & ~(size_t)63;

    memcpy(data, salt, SALT_BYTES);
    memcpy(data + SALT_BYTES, password, length - SALT_BYTES);
    data[length] = 0x80;
    data[padded - 2] = (byte)(length >> 5);
    data[padded - 1] = (byte)(length << 3);

    for (size_t offset = 0; offset < padded; offset += 64) {
        uint32_t w[64];
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

        for (int i = 0; i < 16; ++i) {
            const byte *p = data + offset + i * 4;
            w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t x = w[i - 15], y = w[i - 2];
            uint32_t s0 = RotateRight(x, 7) ^ RotateRight(x, 18) ^ (x >> 3);
            uint32_t s1 = RotateRight(y, 17) ^ RotateRight(y, 19) ^ (y >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        for (int i = 0; i < 64; ++i) {
            uint32_t s1 = RotateRight(e, 6) ^ RotateRight(e, 11) ^ RotateRight(e, 25);
            uint32_t t1 = h + s1 + ((e & f) ^ (~e & g)) + k[i] + w[i];
            uint32_t s0 = RotateRight(a, 2) ^ RotateRight(a, 13) ^ RotateRight(a, 22);
            uint32_t t2 = s0 + ((a & b) ^ (a & c) ^ (b & c));
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }
    for (int i = 0; i < HASH_BYTES; ++i) {
        digest[i] = (byte)(state[i / 4] >> (24 - 8 * (i % 4)));
    }
}

static qboolean VerifyPassword(const nameRule_t *rule, const char *password)
{
    byte digest[HASH_BYTES];
    volatile unsigned diff = 0;

    if (!*password || strlen(password) > MAX_NAME_PASSWORD) {
        return qfalse;
    }
    HashPassword(rule->salt, password, digest);
    for (int i = 0; i < HASH_BYTES; ++i) {
        diff |= digest[i] ^ rule->hash[i];
    }
    return diff == 0 ? qtrue : qfalse;
}

static int FindName(const nameList_t *list, const char *name)
{
    for (int i = 0; i < list->count; ++i) {
        if (!Q_stricmp(list->rules[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static qboolean ValidName(const char *name)
{
    size_t len = strlen(name);
    return len && len < MAX_NAME_LENGTH && name[0] != ' ' && name[len - 1] != ' '
        && !strpbrk(name, "\\\r\n\t\";~`") && !strstr(name, "//") ? qtrue : qfalse;
}

static void EncodeHex(const byte *data, size_t count, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        *out++ = digits[data[i] >> 4];
        *out++ = digits[data[i] & 15];
    }
    *out = '\0';
}

static qboolean DecodeHex(const char *text, size_t count, byte *out)
{
    static const char digits[] = "0123456789abcdef";
    if (strlen(text) != count * 2) {
        return qfalse;
    }
    for (size_t i = 0; i < count; ++i) {
        const char *hi = strchr(digits, tolower((unsigned char)*text++));
        const char *lo = strchr(digits, tolower((unsigned char)*text++));
        if (!hi || !lo) {
            return qfalse;
        }
        out[i] = (byte)(((hi - digits) << 4) | (lo - digits));
    }
    return qtrue;
}

static char *Trim(char *line)
{
    while (*line && (unsigned char)*line <= ' ') {
        ++line;
    }
    char *end = line + strlen(line);
    while (end > line && (unsigned char)end[-1] <= ' ') {
        *--end = '\0';
    }
    return line;
}

static qboolean ParseRule(nameList_t *list, char *line)
{
    nameRule_t rule = {0};
    char *comment = strstr(line, "//");
    if (comment) {
        *comment = '\0';
    }
    line = Trim(line);
    if (!*line) {
        return qtrue;
    }

    if (list == &protectedNames) {
        // Only accept versioned hashes. Never echo malformed records.
        if (strncmp(line, "sha256$", 7)) {
            return qfalse;
        }
        char *salt = line + 7;
        char *hash = strchr(salt, '$');
        if (!hash) {
            return qfalse;
        }
        *hash++ = '\0';
        line = strpbrk(hash, " \t");
        if (!line) {
            return qfalse;
        }
        *line++ = '\0';
        if (!DecodeHex(salt, SALT_BYTES, rule.salt) || !DecodeHex(hash, HASH_BYTES, rule.hash)) {
            return qfalse;
        }
        line = Trim(line);
    } else {
        size_t len = strlen(line);
        if (len >= 5 && !Q_stricmp(line + len - 5, " ~any")) {
            line[len - 5] = '\0';
            line = Trim(line);
            rule.substring = qtrue;
        }
    }
    if (!ValidName(line) || list->count >= ARRAY_LEN(list->rules) || FindName(list, line) >= 0) {
        return qfalse;
    }
    Q_strncpyz(rule.name, line, sizeof(rule.name));
    list->rules[list->count++] = rule;
    return qtrue;
}

static qboolean ListPath(nameList_t *list, char *path)
{
    const char *file = list->file->string;
    const char *dir = FS_GetCurrentGameDir();
    if (!*file || strstr(file, "..") || strpbrk(file, "\\:") || *file == '/'
        || strlen(dir) + strlen(file) + 2 > MAX_QPATH
        || !Q_stricmp(bans.file->string, protectedNames.file->string)) {
        return qfalse;
    }
    Com_sprintf(path, MAX_QPATH, "%s/%s", dir, file);
    return qtrue;
}

static void LoadList(nameList_t *list)
{
    char path[MAX_QPATH];
    fileHandle_t file;
    list->count = 0;
    list->file->modified = qfalse;
    if (!ListPath(list, path)) {
        return;
    }
    long length = FS_BaseDir_FOpenFileRead(path, &file);
    if (length < 0) {
        return;
    }
    char *text = length <= 128 * 1024 ? malloc(length + 1) : NULL;
    if (!text || FS_Read(text, length, file) != (size_t)length) {
        Com_Printf("Cannot read name filter %s\n", path);
        FS_FCloseFile(file);
        free(text);
        return;
    }
    FS_FCloseFile(file);
    text[length] = '\0';

    int number = 0;
    for (char *line = text; line; ) {
        char *next = strchr(line, '\n');
        if (next) {
            *next++ = '\0';
        }
        ++number;
        if (!ParseRule(list, line)) {
            Com_Printf("Skipping invalid or duplicate name filter entry in %s at line %d\n", path, number);
        }
        line = next;
    }
    free(text);
}

static void ReloadNames(void)
{
    LoadList(&bans);
    LoadList(&protectedNames);
}

static void CheckFiles(void)
{
    if (bans.file->modified || protectedNames.file->modified) {
        ReloadNames();
    }
}

static qboolean SaveList(nameList_t *list)
{
    char path[MAX_QPATH];
    fileHandle_t file;
    if (!ListPath(list, path) || !(file = FS_BaseDir_FOpenFileWrite_HomeConfig(path))) {
        return qfalse;
    }
    for (int i = 0; i < list->count; ++i) {
        const nameRule_t *rule = &list->rules[i];
        char line[160];
        if (list == &protectedNames) {
            char salt[2 * SALT_BYTES + 1], hash[2 * HASH_BYTES + 1];
            EncodeHex(rule->salt, SALT_BYTES, salt);
            EncodeHex(rule->hash, HASH_BYTES, hash);
            Com_sprintf(line, sizeof(line), "sha256$%s$%s %s\n", salt, hash, rule->name);
        } else {
            Com_sprintf(line, sizeof(line), "%s%s\n", rule->name, rule->substring ? " ~any" : "");
        }
        size_t length = strlen(line);
        if (FS_Write(line, length, file) != length) {
            FS_FCloseFile(file);
            return qfalse;
        }
    }
    FS_FCloseFile(file);
    return qtrue;
}

static void ListNames(void)
{
    nameList_t *list = !Q_stricmp(Cmd_Argv(0), "listnames") ? &bans : &protectedNames;
    char *end = NULL;
    long page = Cmd_Argc() == 1 ? 1 : strtol(Cmd_Argv(1), &end, 10);
    if (Cmd_Argc() > 2 || page < 1 || page > NAME_PAGES || (Cmd_Argc() == 2 && *end)) {
        Com_Printf("Usage: %s [1-%d]\n", Cmd_Argv(0), NAME_PAGES);
        return;
    }
    CheckFiles();
    Com_Printf("%s names: %d (page %ld)\n", list == &bans ? "Banned" : "Protected", list->count, page);
    int start = (int)(page - 1) * PAGE_SIZE_NAMES;
    for (int i = start; i < list->count && i < start + PAGE_SIZE_NAMES; ++i) {
        Com_Printf("%d. %s%s\n", i + 1, list->rules[i].name, list->rules[i].substring ? " ~any" : "");
    }
}

static void ChangeNameRule(void)
{
    const char *cmd = Cmd_Argv(0);
    const char *name = Cmd_Argv(1);
    const char *arg = Cmd_Argv(2);
    qboolean removing = !Q_stricmpn(cmd, "un", 2) ? qtrue : qfalse;
    nameList_t *list = !Q_stricmp(removing ? cmd + 2 : cmd, "protname") ? &protectedNames : &bans;
    nameRule_t rule = {0};

    if (!ValidName(name) || (removing && Cmd_Argc() != 2)) {
        Com_Printf("Usage: %s <name>%s\n", cmd, removing ? "" : list == &bans ? " [0|1]" : " <password>");
        return;
    }
    if (!removing && list == &bans) {
        if (Cmd_Argc() > 3 || (Cmd_Argc() == 3 && strcmp(arg, "0") && strcmp(arg, "1"))) {
            Com_Printf("Usage: banname <name> [0|1]\n");
            return;
        }
        rule.substring = !strcmp(arg, "1") ? qtrue : qfalse;
    } else if (!removing) {
        if (Cmd_Argc() != 3 || !*arg || strlen(arg) > MAX_NAME_PASSWORD || strpbrk(arg, "\\\";\r\n%")) {
            Com_Printf("Usage: protname <name> <password> (1-%d userinfo characters)\n", MAX_NAME_PASSWORD);
            return;
        }
        if (!Sys_RandomBytes(rule.salt, sizeof(rule.salt))) {
            Com_Printf("Cannot generate a random salt\n");
            return;
        }
        HashPassword(rule.salt, arg, rule.hash);
    }

    CheckFiles();
    int index = FindName(list, name);
    if (removing && index < 0) {
        Com_Printf("Name not found\n");
        return;
    }
    if (index < 0 && list->count >= ARRAY_LEN(list->rules)) {
        Com_Printf("Name list is full\n");
        return;
    }
    // A repeat command updates the password or matching mode in place.
    int oldCount = list->count;
    if (index < 0) {
        index = list->count++;
    }
    nameRule_t old = list->rules[index];
    if (removing) {
        --list->count;
        memmove(&list->rules[index], &list->rules[index + 1], (list->count - index) * sizeof(rule));
    } else {
        Q_strncpyz(rule.name, name, sizeof(rule.name));
        list->rules[index] = rule;
    }
    if (!SaveList(list)) {
        if (removing) {
            memmove(&list->rules[index + 1], &list->rules[index], (list->count - index) * sizeof(rule));
        }
        list->rules[index] = old;
        list->count = oldCount;
        Com_Printf("Cannot save name filter. Check the configured file path and permissions.\n");
        return;
    }
    Com_Printf("%s: name filter updated\n", cmd);
}

void SV_NameFilterAddCommands(void)
{
    Cmd_AddCommand("banname", ChangeNameRule);
    Cmd_AddCommand("unbanname", ChangeNameRule);
    Cmd_AddCommand("listnames", ListNames);
    Cmd_AddCommand("protname", ChangeNameRule);
    Cmd_AddCommand("unprotname", ChangeNameRule);
    Cmd_AddCommand("listprotnames", ListNames);
    Cmd_AddCommand("rehashnames", ReloadNames);
}

void SV_NameFilterInit(void)
{
    bans.file = Cvar_Get("sv_nameBanFile", "namefilter.cfg", CVAR_ARCHIVE);
    protectedNames.file = Cvar_Get("sv_protNameFile", "protectednamefilter.cfg", CVAR_ARCHIVE);
    ReloadNames();
}

static int StripPassword(char *userinfo, char *password)
{
    const char *cursor = userinfo;
    int passwords = 0;

    // Info_RemoveKey removes one pair and has smaller field buffers than
    // MAX_INFO_STRING. Check bounds first and strip every spelling/duplicate.
    if (strlen(userinfo) >= MAX_INFO_STRING) {
        userinfo[0] = '\0';
        return -1;
    }
    while (*cursor) {
        char key[MAX_INFO_STRING], value[MAX_INFO_STRING];
        const char *start = cursor;
        Info_NextPair(&cursor, key, value);
        if (strlen(key) >= MAX_INFO_KEY || strlen(value) >= MAX_INFO_VALUE) {
            userinfo[0] = '\0';
            return -1;
        }
        if (!Q_stricmp(key, "cl_namepass")) {
            if (!strchr(start + (*start == '\\'), '\\')) {
                // A dangling key has no separator and Info_RemoveKey cannot remove it.
                userinfo[0] = '\0';
                return -1;
            }
            if (!passwords && password) {
                Q_strncpyz(password, value, MAX_INFO_VALUE);
            }
            ++passwords;
        }
    }
    for (int i = 0; i < passwords; ++i) {
        Info_RemoveKey(userinfo, "cl_namepass");
    }
    return passwords;
}

void SV_StripNamePassword(char *userinfo)
{
    StripPassword(userinfo, NULL);
}

const char *SV_NameFilterCheck(char *userinfo, const char *previousInfo)
{
    char name[MAX_NAME_LENGTH], password[MAX_INFO_VALUE];
    int passwords = StripPassword(userinfo, password);
    if (passwords < 0) {
        return "Invalid userinfo.";
    }

    CheckFiles();
    if (!bans.count && !protectedNames.count) {
        return NULL;
    }

    // Match the same trimmed, truncated display name as G_ClientUserinfoChanged.
    const char *rawName = Info_ValueForKey(userinfo, "name");
    Com_SanitizeName(rawName, name, sizeof(name));
    for (int i = 0; i < bans.count; ++i) {
        const nameRule_t *rule = &bans.rules[i];
        if (rule->substring ? Q_stristr(name, rule->name) != NULL : !Q_stricmp(name, rule->name)) {
            return "This player name is banned.";
        }
    }
    int index = FindName(&protectedNames, name);
    if (index >= 0) {
        // A fresh gamestate clears user-created client cvars. An unrelated
        // update may keep the already accepted name without resending a secret.
        if (!passwords && previousInfo && !strcmp(rawName, Info_ValueForKey(previousInfo, "name"))) {
            return NULL;
        }
        if (passwords != 1 || !VerifyPassword(&protectedNames.rules[index], password)) {
            return "This player name is password protected.";
        }
    }
    return NULL;
}
