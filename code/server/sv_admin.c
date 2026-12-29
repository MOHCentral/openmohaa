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
#include "server.h"
#include "sv_admin_hash.h"
#include "../qcommon/admin_credentials.h"
#include <errno.h>
#include <ctype.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <arpa/inet.h>
#endif

#define ADMIN_CAPACITY 64
#define ADMIN_ROUNDS 600000
#define ADMIN_WINDOW 60000
#define ADMIN_ATTEMPTS 5
#define ADMIN_CHARS "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-."

typedef struct {
    char login[32];
    int rights, rounds;
    byte salt[16], digest[32];
} account_t;

typedef struct {
    account_t *account, *pending;
    adminHash_t job;
    int muted;
} session_t;

typedef struct {
    netadr_t address;
    unsigned start, attempts;
} attempts_t;

typedef struct {
    char name[MAX_NAME_LENGTH];
    char owner[32];
} rule_t;

static cvar_t *adminFile;
static account_t accounts[ADMIN_CAPACITY];
static int count;
static session_t sessions[MAX_CLIENTS];
static attempts_t attempts[2 * MAX_CLIENTS];
static rule_t protectedNames[ADMIN_CAPACITY], bannedNames[ADMIN_CAPACITY], filters[ADMIN_CAPACITY];

static void Reply(client_t *cl, const char *text)
{
    SV_SendServerCommand(cl, "print \"Admin: %s\n\"", text);
}

static int Number(const char *s, int max)
{
    if (!*s || strlen(s) > 9 || s[strspn(s, "0123456789")]) {
        return -1;
    }
    int value = atoi(s);
    return value <= max ? value : -1;
}

static int ValidLogin(const char *name)
{
    if (!name || !*name || strlen(name) >= sizeof(accounts[0].login)
        || strstr(name, "//") || strstr(name, "/*")) {
        return 0;
    }
    for (const unsigned char *s = (const unsigned char *)name; *s; ++s) {
        if (*s <= 32 || *s >= 127 || *s == '"' || *s == '\\' || *s == ';') {
            return 0;
        }
    }
    return 1;
}

static account_t *FindAccountIn(account_t *list, int listCount, const char *name)
{
    for (int i = 0; i < listCount; ++i) {
        if (!Q_stricmp(list[i].login, name)) {
            return &list[i];
        }
    }
    return NULL;
}

static account_t *FindAccount(const char *name)
{
    return FindAccountIn(accounts, count, name);
}

static int Decode(const char *hex, byte *bytes, size_t size)
{
    const char *digits = "0123456789abcdef";
    if (strlen(hex) != size * 2) {
        return 0;
    }
    for (size_t i = 0; i < size; ++i) {
        const char *hi = strchr(digits, tolower((unsigned char)*hex++));
        const char *lo = strchr(digits, tolower((unsigned char)*hex++));
        if (!hi || !lo) {
            return 0;
        }
        bytes[i] = (byte)((hi - digits) * 16 + (lo - digits));
    }
    return 1;
}

typedef enum {
    LOAD_OK,
    LOAD_MISSING,
    LOAD_INVALID_PATH,
    LOAD_PLAINTEXT,
    LOAD_ERROR
} loadStatus_t;

static void StripUtf8Bom(char *line)
{
    if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) {
        memmove(line, line + 3, strlen(line + 3) + 1);
    }
}

static int ParseRightsToken(const char *tok)
{
    if (!tok || (strncmp(tok, "access=", 7) && strncmp(tok, "rights=", 7))) {
        return -1;
    }
    return Number(tok + 7, ACCESSLEVEL_MAX);
}

static int ParseHashedFields(const char *loginTok, char *hashTok, const char *accessTok, account_t *out)
{
    const char prefix[] = "hash=pbkdf2_sha256:";
    if (!loginTok || strncmp(loginTok, "login=", 6) || !ValidLogin(loginTok + 6)
        || !hashTok || strncmp(hashTok, prefix, sizeof(prefix) - 1)) {
        return 0;
    }
    int rights = ParseRightsToken(accessTok);
    char *iterations = hashTok + sizeof(prefix) - 1;
    char *salt = strchr(iterations, ':');
    char *digest = salt ? strchr(salt + 1, ':') : NULL;
    if (rights <= 0 || !digest) {
        return 0;
    }
    *salt++ = 0;
    *digest++ = 0;
    account_t parsed = {0};
    parsed.rights = rights;
    parsed.rounds = Number(iterations, 1000000);
    if (parsed.rounds < 100000 || !Decode(salt, parsed.salt, sizeof(parsed.salt))
        || !Decode(digest, parsed.digest, sizeof(parsed.digest))) {
        return 0;
    }
    strcpy(parsed.login, loginTok + 6);
    *out = parsed;
    return 1;
}

static int ParseAccount(char *line, int *sawPlaintext)
{
    char *login = strtok(line, " \t\r\n");
    if (!login || *login == '#' || !strncmp(login, "//", 2)) {
        return 1;
    }

    char *hash = strtok(NULL, " \t\r\n");
    char *access = strtok(NULL, " \t\r\n");
    if ((hash && !strncmp(hash, "password=", 9)) || (access && !strncmp(access, "password=", 9))) {
        if (sawPlaintext) {
            *sawPlaintext = 1;
        }
        return 0;
    }
    if (count == ADMIN_CAPACITY || strncmp(login, "login=", 6) || !ValidLogin(login + 6)
        || FindAccount(login + 6) || strtok(NULL, " \t\r\n")
        || !ParseHashedFields(login, hash, access, &accounts[count])) {
        return 0;
    }
    ++count;
    return 1;
}

// Do not search downloaded packs, mod search paths or execute the account file.
static int BuildPathForName(const char *root, const char *name, char *out, size_t outSize)
{
    if (out && outSize) {
        out[0] = '\0';
    }
    if (!root || !*root || !name || !*name || *name == '.' || strstr(name, "..")
        || name[strspn(name, ADMIN_CHARS)] || strlen(name) >= MAX_QPATH
        || !out || !outSize
        || strlen(root) + strlen(FS_GetCurrentGameDir()) + strlen(name) + 8 >= outSize) {
        return 0;
    }
    const char *built = FS_BuildOSPath(root, FS_GetCurrentGameDir(), name);
    if (!built || !*built || strlen(built) >= outSize) {
        return 0;
    }
    Q_strncpyz(out, built, (int)outSize);
    return 1;
}

void SV_AdminSync(client_t *cl)
{
    int slot = (int)(cl - svs.clients);
    account_t *a = sessions[slot].account;
    if (count && cl->state == CS_ACTIVE && sv.state == SS_GAME && ge) {
        char command[64];
        snprintf(command, sizeof(command), "sv_setadminrights %d %d", slot, a ? a->rights : 0);
        Cmd_TokenizeString(command);
        SV_GameCommand();
    }
}

static void Logout(client_t *cl)
{
    session_t *session = &sessions[cl - svs.clients];
    SV_AdminWipe(&session->job, sizeof(session->job));
    session->pending = NULL;
    if (session->account) {
        session->account = NULL;
        SV_AdminSync(cl);
    }
}

void SV_AdminReset(client_t *cl)
{
    Logout(cl);
    sessions[cl - svs.clients].muted = 0;
}

static void RevokeAll(void)
{
    for (int i = 0; i < svs.iNumClients; ++i) {
        Logout(&svs.clients[i]);
    }
}

// A malformed file fails closed. Never overwrite an unreadable or malformed
// file from an add/delete command.
static loadStatus_t Load(char *loadedPath, size_t loadedPathSize, char *fallbackPath, size_t fallbackPathSize)
{
    char homePath[MAX_OSPATH];
    char basePath[MAX_OSPATH];
    count = 0;
    if (loadedPath && loadedPathSize) {
        loadedPath[0] = '\0';
    }
    if (fallbackPath && fallbackPathSize) {
        fallbackPath[0] = '\0';
    }
    if (!BuildPathForName(Cvar_VariableString("fs_homeconfigpath"), adminFile->string, homePath, sizeof(homePath))) {
        return LOAD_INVALID_PATH;
    }
    if (!BuildPathForName(Cvar_VariableString("fs_basepath"), adminFile->string, basePath, sizeof(basePath))
#ifdef _WIN32
        || !Q_stricmp(homePath, basePath)
#else
        || !strcmp(homePath, basePath)
#endif
    ) {
        basePath[0] = '\0';
    }
    if (loadedPath && loadedPathSize) {
        Q_strncpyz(loadedPath, homePath, (int)loadedPathSize);
    }
    if (fallbackPath && fallbackPathSize) {
        Q_strncpyz(fallbackPath, basePath, (int)fallbackPathSize);
    }

    FILE *file = fopen(homePath, "rb");
    if (!file) {
        if (errno == ENOENT && basePath[0]) {
            file = fopen(basePath, "rb");
            if (file) {
                if (loadedPath && loadedPathSize) {
                    Q_strncpyz(loadedPath, basePath, (int)loadedPathSize);
                }
            } else if (errno == ENOENT) {
                return LOAD_MISSING;
            } else {
                if (loadedPath && loadedPathSize) {
                    Q_strncpyz(loadedPath, basePath, (int)loadedPathSize);
                }
                return LOAD_ERROR;
            }
        } else {
            return errno == ENOENT ? LOAD_MISSING : LOAD_ERROR;
        }
    }

    char line[256];
    int valid = 1;
    int sawPlaintext = 0;
    int firstLine = 1;
    size_t len = 0;
    int c;
    while ((c = fgetc(file)) != EOF) {
        if (c == '\n') {
            line[len] = 0;
            if (firstLine) {
                StripUtf8Bom(line);
                firstLine = 0;
            }
            if (!ParseAccount(line, &sawPlaintext)) {
                valid = 0;
                break;
            }
            len = 0;
        } else if (!c || len == sizeof(line) - 1) {
            valid = 0;
            break;
        } else {
            line[len++] = (char)c;
        }
    }
    line[len] = 0;
    if (firstLine && len) {
        StripUtf8Bom(line);
    }
    if (!valid || ferror(file) || (len && !ParseAccount(line, &sawPlaintext))) {
        count = 0;
        fclose(file);
        return sawPlaintext ? LOAD_PLAINTEXT : LOAD_ERROR;
    }
    fclose(file);
    return LOAD_OK;
}

static int Save(char *savedPath, size_t savedPathSize)
{
    char path[MAX_OSPATH];
    char temp[MAX_OSPATH];
    if (savedPath && savedPathSize) {
        savedPath[0] = '\0';
    }
    if (!BuildPathForName(Cvar_VariableString("fs_homeconfigpath"), adminFile->string, path, sizeof(path))
        || FS_CreatePath(path) || strlen(path) + 5 > sizeof(temp)) {
        return 0;
    }
    snprintf(temp, sizeof(temp), "%s.tmp", path);
#ifdef _WIN32
    int fd = _open(temp, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
    if (fd < 0) {
        return 0;
    }
    FILE *file = _fdopen(fd, "wb");
    if (!file) {
        _close(fd);
        remove(temp);
        return 0;
    }
#else
    int fd = open(temp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        return 0;
    }
    if (fchmod(fd, S_IRUSR | S_IWUSR)) {
        close(fd);
        remove(temp);
        return 0;
    }
    FILE *file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        remove(temp);
        return 0;
    }
#endif
    for (int i = 0; i < count; ++i) {
        const account_t *a = &accounts[i];
        fprintf(file, "login=%s hash=pbkdf2_sha256:%d:", a->login, a->rounds);
        for (size_t j = 0; j < sizeof(a->salt); ++j) {
            fprintf(file, "%02x", a->salt[j]);
        }
        fputc(':', file);
        for (size_t j = 0; j < sizeof(a->digest); ++j) {
            fprintf(file, "%02x", a->digest[j]);
        }
        fprintf(file, " access=%d\n", a->rights);
    }
    int failed = ferror(file);
    if (!fclose(file) && !failed) {
#ifdef _WIN32
        if (MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING)) {
#else
        if (!rename(temp, path)) {
#endif
            if (savedPath && savedPathSize) {
                Q_strncpyz(savedPath, path, (int)savedPathSize);
            }
            return 1;
        }
    }
    remove(temp);
    return 0;
}

static void CheckLegacyRebornFile(const char *primaryPath)
{
    static const char *const legacyNames[] = {"admins.ini", "admin.ini"};
    const char *roots[] = {Cvar_VariableString("fs_homeconfigpath"), Cvar_VariableString("fs_basepath")};
    for (size_t r = 0; r < ARRAY_LEN(roots); ++r) {
        for (size_t i = 0; i < ARRAY_LEN(legacyNames); ++i) {
            if (!Q_stricmp(legacyNames[i], adminFile->string)) {
                continue;
            }
            char candidate[MAX_OSPATH];
            if (!BuildPathForName(roots[r], legacyNames[i], candidate, sizeof(candidate))) {
                continue;
            }
            FILE *f = fopen(candidate, "rb");
            if (f) {
                fclose(f);
                Com_Printf("Found legacy Reborn '%s', but plaintext admin files are not loaded automatically. Run 'sv_admin_import %s' to convert it into hashed '%s', or use sv_admin_add.\n", candidate, legacyNames[i], primaryPath);
                return;
            }
        }
    }
}

static void Reload(void)
{
    char loadedPath[MAX_OSPATH];
    char fallbackPath[MAX_OSPATH];
    RevokeAll();
    loadStatus_t status = Load(loadedPath, sizeof(loadedPath), fallbackPath, sizeof(fallbackPath));
    switch (status) {
    case LOAD_INVALID_PATH:
        Com_Printf("Admin account file path invalid (sv_adminFile='%s'). Admin login disabled.\n", adminFile->string);
        break;
    case LOAD_MISSING:
        if (fallbackPath[0]) {
            Com_Printf("Admin account file not found at '%s' or '%s' (sv_adminFile='%s'). Admin login disabled; use sv_admin_add to create accounts.\n", loadedPath, fallbackPath, adminFile->string);
        } else {
            Com_Printf("Admin account file '%s' not found (sv_adminFile='%s'). Admin login disabled; use sv_admin_add to create accounts.\n", loadedPath, adminFile->string);
        }
        CheckLegacyRebornFile(loadedPath);
        break;
    case LOAD_PLAINTEXT:
        Com_Printf("Admin account file '%s' uses plaintext 'password=' entries, which are not supported. Run 'sv_admin_import %s' to convert it to hashed accounts, or use sv_admin_add. Admin login disabled.\n", loadedPath, adminFile->string);
        break;
    case LOAD_ERROR:
        Com_Printf("Admin account file '%s' is invalid or unreadable. Admin login disabled.\n", loadedPath);
        break;
    case LOAD_OK:
        if (count == 0) {
            Com_Printf("Admin account file '%s' has no accounts. Admin login disabled; use sv_admin_add to create accounts.\n", loadedPath);
        } else {
            Com_Printf("Loaded %d server admin account%s from '%s'.\n", count, count == 1 ? "" : "s", loadedPath);
        }
        break;
    }
}

void SV_AdminStartup(void)
{
    memset(sessions, 0, sizeof(sessions));
    memset(protectedNames, 0, sizeof(protectedNames));
    memset(bannedNames, 0, sizeof(bannedNames));
    memset(filters, 0, sizeof(filters));
    Reload();
}

static void List(void)
{
    for (int i = 0; i < count; ++i) {
        Com_Printf("%s access=%d\n", accounts[i].login, accounts[i].rights);
    }
    Com_Printf("%d server admin accounts.\n", count);
}

static void Edit(void)
{
    int add = !Q_stricmp(Cmd_Argv(0), "sv_admin_add");
    int rights = Number(Cmd_Argv(3), ACCESSLEVEL_MAX);
    const char *password = Cmd_Argv(2);
    char login[32];
    if (Cmd_Argc() != (add ? 4 : 2) || !ValidLogin(Cmd_Argv(1))
        || (add && (rights <= 0 || !*password || strlen(password) > 128))) {
        Com_Printf("Usage: sv_admin_add <login> <password> <access> or sv_admin_del <login>\n");
        return;
    }
    strcpy(login, Cmd_Argv(1));
    account_t entry = {0};
    if (add) {
        if (!Sys_RandomBytes(entry.salt, sizeof(entry.salt))) {
            Com_Printf("Could not generate an admin salt.\n");
            return;
        }
        adminHash_t job;
        strcpy(entry.login, login);
        entry.rights = rights;
        entry.rounds = ADMIN_ROUNDS;
        SV_AdminHashStart(&job, password, entry.salt, sizeof(entry.salt), entry.rounds);
        SV_AdminWipe(Cmd_Argv(2), strlen(password));
        SV_AdminWipe(Cmd_Cmd(), strlen(Cmd_Cmd()));
        SV_AdminHashStep(&job, job.remaining);
        memcpy(entry.digest, job.digest, sizeof(entry.digest));
        SV_AdminWipe(&job, sizeof(job));
    }

    char loadedPath[MAX_OSPATH];
    char savePath[MAX_OSPATH];
    RevokeAll();
    loadStatus_t status = Load(loadedPath, sizeof(loadedPath), NULL, 0);
    if (status == LOAD_PLAINTEXT) {
        Com_Printf("Cannot edit plaintext admin file '%s'. Run 'sv_admin_import %s' first.\n", loadedPath, adminFile->string);
        return;
    }
    if (status != LOAD_OK && status != LOAD_MISSING) {
        Com_Printf("Cannot edit invalid or unreadable admin file.\n");
        return;
    }
    account_t *existing = FindAccount(login);
    if (add) {
        if (existing || count == ADMIN_CAPACITY) {
            Com_Printf("Account already exists or admin file full.\n");
            return;
        }
        accounts[count++] = entry;
    } else {
        if (!existing) {
            Com_Printf("Unknown admin account.\n");
            return;
        }
        *existing = accounts[--count];
    }
    if (!Save(savePath, sizeof(savePath))) {
        Load(NULL, 0, NULL, 0);
        Com_Printf("Failed to save admin file.\n");
        return;
    }
    Com_Printf("Admin account %s %s (%s).\n", login, add ? "added" : "deleted", savePath);
}

static int ParseImportLine(char *line, account_t *list, int *listCount)
{
    char *login = strtok(line, " \t\r\n");
    if (!login || *login == '#' || !strncmp(login, "//", 2)) {
        return 1;
    }

    char *cred = strtok(NULL, " \t\r\n");
    char *access = strtok(NULL, " \t\r\n");
    if (*listCount == ADMIN_CAPACITY || strncmp(login, "login=", 6) || !ValidLogin(login + 6)
        || FindAccountIn(list, *listCount, login + 6) || !cred || !access || strtok(NULL, " \t\r\n")) {
        return 0;
    }

    if (!strncmp(cred, "password=", 9)) {
        int rights = ParseRightsToken(access);
        const char *pw = cred + 9;
        if (rights <= 0 || !*pw || strlen(pw) > 128) {
            return 0;
        }
        account_t entry = {0};
        if (!Sys_RandomBytes(entry.salt, sizeof(entry.salt))) {
            return 0;
        }
        adminHash_t job;
        strcpy(entry.login, login + 6);
        entry.rights = rights;
        entry.rounds = ADMIN_ROUNDS;
        SV_AdminHashStart(&job, pw, entry.salt, sizeof(entry.salt), entry.rounds);
        SV_AdminHashStep(&job, job.remaining);
        memcpy(entry.digest, job.digest, sizeof(entry.digest));
        SV_AdminWipe(&job, sizeof(job));
        list[(*listCount)++] = entry;
        return 1;
    }

    if (!strncmp(cred, "hash=pbkdf2_sha256:", 19)) {
        if (!ParseHashedFields(login, cred, access, &list[*listCount])) {
            return 0;
        }
        ++(*listCount);
        return 1;
    }
    return 0;
}

static void Import(void)
{
    if (Cmd_Argc() > 2) {
        Com_Printf("Usage: sv_admin_import [filename]\n");
        return;
    }
    const char *srcName = Cmd_Argc() == 2 ? Cmd_Argv(1) : "admins.ini";
    char homeSrc[MAX_OSPATH];
    char baseSrc[MAX_OSPATH];
    char srcPath[MAX_OSPATH];
    if (!BuildPathForName(Cvar_VariableString("fs_homeconfigpath"), srcName, homeSrc, sizeof(homeSrc))) {
        Com_Printf("Invalid admin import filename '%s'.\n", srcName);
        return;
    }
    if (!BuildPathForName(Cvar_VariableString("fs_basepath"), srcName, baseSrc, sizeof(baseSrc))
#ifdef _WIN32
        || !Q_stricmp(homeSrc, baseSrc)
#else
        || !strcmp(homeSrc, baseSrc)
#endif
    ) {
        baseSrc[0] = '\0';
    }
    Q_strncpyz(srcPath, homeSrc, (int)sizeof(srcPath));
    FILE *file = fopen(homeSrc, "rb");
    if (!file) {
        if (errno == ENOENT && baseSrc[0]) {
            file = fopen(baseSrc, "rb");
            if (file) {
                Q_strncpyz(srcPath, baseSrc, (int)sizeof(srcPath));
            } else if (errno == ENOENT) {
                Com_Printf("Admin import file not found at '%s' or '%s'.\n", homeSrc, baseSrc);
                return;
            } else {
                Com_Printf("Admin import file '%s' is unreadable.\n", baseSrc);
                return;
            }
        } else if (errno == ENOENT) {
            Com_Printf("Admin import file not found at '%s'.\n", homeSrc);
            return;
        } else {
            Com_Printf("Admin import file '%s' is unreadable.\n", homeSrc);
            return;
        }
    }

    account_t imported[ADMIN_CAPACITY];
    int importedCount = 0;
    char line[256];
    int valid = 1;
    int lineNum = 1;
    size_t len = 0;
    int c;
    while ((c = fgetc(file)) != EOF) {
        if (c == '\n') {
            line[len] = 0;
            if (lineNum == 1) {
                StripUtf8Bom(line);
            }
            if (!ParseImportLine(line, imported, &importedCount)) {
                valid = 0;
                SV_AdminWipe(line, sizeof(line));
                break;
            }
            SV_AdminWipe(line, sizeof(line));
            len = 0;
            ++lineNum;
        } else if (!c || len == sizeof(line) - 1) {
            valid = 0;
            SV_AdminWipe(line, sizeof(line));
            break;
        } else {
            line[len++] = (char)c;
        }
    }
    if (valid && !ferror(file) && len) {
        line[len] = 0;
        if (lineNum == 1) {
            StripUtf8Bom(line);
        }
        if (!ParseImportLine(line, imported, &importedCount)) {
            valid = 0;
        }
    }
    SV_AdminWipe(line, sizeof(line));
    int readErr = ferror(file);
    fclose(file);
    if (!valid || readErr) {
        Com_Printf("Import failed at line %d of '%s'. No changes made.\n", lineNum, srcPath);
        return;
    }
    if (importedCount == 0) {
        Com_Printf("No admin accounts found in '%s'.\n", srcPath);
        return;
    }

    char destPath[MAX_OSPATH];
    char savePath[MAX_OSPATH];
    RevokeAll();
    loadStatus_t status = Load(destPath, sizeof(destPath), NULL, 0);
    if (status == LOAD_PLAINTEXT && !Q_stricmp(srcName, adminFile->string)) {
        count = 0;
    } else if (status != LOAD_OK && status != LOAD_MISSING) {
        Com_Printf("Cannot import into invalid or unreadable admin file.\n");
        return;
    }

    int toAdd = 0;
    for (int i = 0; i < importedCount; ++i) {
        if (!FindAccountIn(accounts, count, imported[i].login)) {
            ++toAdd;
        }
    }
    if (count + toAdd > ADMIN_CAPACITY) {
        Load(NULL, 0, NULL, 0);
        Com_Printf("Import exceeds maximum of %d admin accounts. No changes made.\n", ADMIN_CAPACITY);
        return;
    }
    int added = 0, skipped = 0;
    for (int i = 0; i < importedCount; ++i) {
        if (FindAccountIn(accounts, count, imported[i].login)) {
            ++skipped;
        } else {
            accounts[count++] = imported[i];
            ++added;
        }
    }
    if (!Save(savePath, sizeof(savePath))) {
        Load(NULL, 0, NULL, 0);
        Com_Printf("Failed to save imported admin accounts.\n");
        return;
    }
    if (skipped > 0) {
        Com_Printf("Imported %d admin account%s from '%s' into '%s' (%d duplicate%s skipped).\n",
            added, added == 1 ? "" : "s", srcPath, savePath, skipped, skipped == 1 ? "" : "s");
    } else {
        Com_Printf("Imported %d admin account%s from '%s' into '%s'.\n",
            added, added == 1 ? "" : "s", srcPath, savePath);
    }
#ifdef _WIN32
    if (Q_stricmp(srcPath, savePath)) {
#else
    if (strcmp(srcPath, savePath)) {
#endif
        Com_Printf("Remove the plaintext file '%s' once verified.\n", srcPath);
    }
}

void SV_AdminRegister(void)
{
    adminFile = Cvar_Get("sv_adminFile", "admins.cfg", CVAR_PROTECTED);
    Cmd_AddCommand("sv_admin_add", Edit);
    Cmd_AddCommand("sv_admin_del", Edit);
    Cmd_AddCommand("sv_admin_import", Import);
    Cmd_AddCommand("sv_admin_reload", Reload);
    Cmd_AddCommand("sv_admin_list", List);
}

// Charge an attempt before scheduling expensive work. Entries survive
// disconnects and port changes. A full table fails closed until expiry.
static int TakeAttempt(netadr_t address)
{
    unsigned now = (unsigned)Sys_Milliseconds();
    attempts_t *freeEntry = NULL;
    for (size_t i = 0; i < ARRAY_LEN(attempts); ++i) {
        attempts_t *entry = &attempts[i];
        if (!entry->attempts || now - entry->start >= ADMIN_WINDOW) {
            freeEntry = entry;
        } else if (NET_CompareBaseAdr(address, entry->address)) {
            if (entry->attempts >= ADMIN_ATTEMPTS) {
                return 0;
            }
            ++entry->attempts;
            return 1;
        }
    }
    if (!freeEntry) {
        return 0;
    }
    freeEntry->address = address;
    freeEntry->start = now;
    freeEntry->attempts = 1;
    return 1;
}

static void Login(client_t *cl)
{
    session_t *session = &sessions[cl - svs.clients];
    if (session->account || session->job.remaining) {
        Reply(cl, "Already logged in or authenticating. Use ad_logout first.");
        return;
    }
    if (Cmd_Argc() == 1) {
        Reply(cl, "Usage: ad_login <login> <password>");
        return;
    }
    if (!TakeAttempt(cl->netchan.remoteAddress)) {
        Reply(cl, "Too many login attempts. Try again later.");
        return;
    }
    if (Cmd_Argc() != 3 || !ValidLogin(Cmd_Argv(1)) || !*Cmd_Argv(2) || strlen(Cmd_Argv(2)) > 128) {
        Reply(cl, "Invalid login or password.");
        return;
    }
    session->pending = FindAccount(Cmd_Argv(1));
    // Do the same work for an unknown account, but never grant it rights.
    account_t *a = session->pending ? session->pending : accounts;
    SV_AdminHashStart(&session->job, Cmd_Argv(2), a->salt, sizeof(a->salt), a->rounds);
    Reply(cl, "Checking credentials.");
}

// Share a single time budget across all clients, round-robin. A slot reset
// or account reload wipes unfinished work before the slot can be reused.
void SV_AdminFrame(void)
{
    static unsigned cursor;
    if (!count || sv.state != SS_GAME || !svs.iNumClients) {
        return;
    }
    for (int n = 0; n < svs.iNumClients; ++n) {
        int i = cursor++ % svs.iNumClients;
        session_t *session = &sessions[i];
        if (!session->job.remaining) {
            continue;
        }
        client_t *cl = &svs.clients[i];
        if (cl->state != CS_ACTIVE) {
            continue;
        }
        unsigned start = (unsigned)Sys_Milliseconds();
        do {
            SV_AdminHashStep(&session->job, 256);
        } while (session->job.remaining && (unsigned)Sys_Milliseconds() - start < 4);

        if (!session->job.remaining) {
            account_t *a = session->pending;
            int match = SV_AdminDigestEqual(session->job.digest, a ? a->digest : accounts[0].digest);
            session->pending = NULL;
            SV_AdminWipe(&session->job, sizeof(session->job));
            if (match && a) {
                session->account = a;
                SV_AdminSync(cl);
                Com_Printf("Admin: client %d (%s) logged in as '%s' (rights=%d).\n", i, NET_AdrToString(cl->netchan.remoteAddress), a->login, a->rights);
                Reply(cl, "Logged in.");
            } else {
                Com_Printf("Admin: failed login attempt from client %d (%s).\n", i, NET_AdrToString(cl->netchan.remoteAddress));
                Reply(cl, "Invalid login or password.");
            }
        }
        return;
    }
}

void SV_AdminStripUserinfo(char *info)
{
    static const char *keys[] = {"ad_login", "ad_password", "adminpassword", "admin_password"};
    for (size_t i = 0; i < ARRAY_LEN(keys); ++i) {
        size_t len;
        do {
            len = strlen(info);
            Info_RemoveKey(info, keys[i]);
        } while (strlen(info) < len);
    }
}

static rule_t *FindRule(rule_t *rules, const char *name)
{
    for (int i = 0; i < ADMIN_CAPACITY; ++i) {
        if (!Q_stricmp(rules[i].name, name)) {
            return &rules[i];
        }
    }
    return NULL;
}

int SV_AdminNameAllowed(const client_t *cl, const char *name)
{
    char clean[MAX_NAME_LENGTH];
    if (!count) {
        return 1;
    }
    Com_SanitizeName(name, clean, sizeof(clean));
    Q_CleanStr(clean);
    if (!*clean) {
        return 1;
    }
    rule_t *rule = FindRule(protectedNames, clean);
    account_t *a = cl ? sessions[cl - svs.clients].account : NULL;
    return !FindRule(bannedNames, clean) && (!rule || (a && !Q_stricmp(rule->owner, a->login)));
}

static int BlockChat(client_t *cl)
{
    if (sessions[cl - svs.clients].muted) {
        return 1;
    }
    char text[MAX_STRING_CHARS];
    Q_strncpyz(text, Cmd_ArgsFrom(!Q_stricmp(Cmd_Argv(0), "dmmessage") ? 2 : 1), sizeof(text));
    Q_CleanStr(text);
    for (int i = 0; i < ADMIN_CAPACITY; ++i) {
        if (*filters[i].name && Q_stristr(text, filters[i].name)) {
            return 1;
        }
    }
    return 0;
}

typedef enum {
    PROTECT, UNPROTECT, PROTECTED, MAP, RESTART, GAMETYPE, FRAGS, TIME_LIMIT,
    KICK_NAME, KICK_ID, BAN_IP, BAN_ID, BAN_NAME, LIST_IPS, LIST_NAMES,
    UNBAN_IP, UNBAN_NAME, FILTER_ADD, FILTER_REMOVE, FILTER_LIST, MUTE, ADMINS, RCON
} action_t;

typedef struct {
    const char *cmd;
    int mask;
    action_t action;
    int minArgs, maxArgs;
} permission_t;

static const permission_t permissions[] = {
    {"ad_protname", ACCESSLEVEL_PROTECTNAME, PROTECT, 1, 2},
    {"ad_unprotname", ACCESSLEVEL_PROTECTNAME, UNPROTECT, 1, 1},
    {"ad_listprotnames", ACCESSLEVEL_PROTECTNAME, PROTECTED, 0, 1},
    {"ad_map", ACCESSLEVEL_MAPCHANGE, MAP, 1, 1},
    {"ad_restart", ACCESSLEVEL_RESTART, RESTART, 0, 0},
    {"ad_gametype", ACCESSLEVEL_GAMETYPE, GAMETYPE, 1, 1},
    {"ad_fraglimit", ACCESSLEVEL_FRAGLIMIT, FRAGS, 1, 1},
    {"ad_timelimit", ACCESSLEVEL_TIMELIMIT, TIME_LIMIT, 1, 1},
    {"ad_kick", ACCESSLEVEL_KICK, KICK_NAME, 1, 1},
    {"ad_kickr", ACCESSLEVEL_KICK, KICK_NAME, 2, 1 + MAX_REASON_LENGTH},
    {"ad_clientkick", ACCESSLEVEL_KICK, KICK_ID, 1, 1},
    {"ad_clientkickr", ACCESSLEVEL_KICK, KICK_ID, 2, 1 + MAX_REASON_LENGTH},
    {"ad_banip", ACCESSLEVEL_BAN, BAN_IP, 1, 1},
    {"ad_banipr", ACCESSLEVEL_BAN, BAN_IP, 2, 1 + MAX_REASON_LENGTH},
    {"ad_banid", ACCESSLEVEL_BAN, BAN_ID, 1, 1},
    {"ad_banidr", ACCESSLEVEL_BAN, BAN_ID, 2, 1 + MAX_REASON_LENGTH},
    {"ad_banname", ACCESSLEVEL_BAN, BAN_NAME, 1, 1},
    {"ad_listips", ACCESSLEVEL_BAN | ACCESSLEVEL_REMOVEBAN, LIST_IPS, 0, 1},
    {"ad_listnames", ACCESSLEVEL_BAN | ACCESSLEVEL_REMOVEBAN, LIST_NAMES, 0, 1},
    {"ad_unbanip", ACCESSLEVEL_REMOVEBAN, UNBAN_IP, 1, 1},
    {"ad_unbanname", ACCESSLEVEL_REMOVEBAN, UNBAN_NAME, 1, 1},
    {"ad_chatfilteradd", ACCESSLEVEL_CHATFILTER, FILTER_ADD, 1, 1},
    {"ad_chatfilterremove", ACCESSLEVEL_CHATFILTER, FILTER_REMOVE, 1, 1},
    {"ad_listchatfilter", ACCESSLEVEL_CHATFILTER, FILTER_LIST, 0, 1},
    {"ad_dischat", ACCESSLEVEL_CHATFILTER, MUTE, 1, 1},
    {"ad_listadmins", ACCESSLEVEL_LISTADMINS, ADMINS, 0, 1},
    {"ad_rcon", ACCESSLEVEL_RCON, RCON, 1, MAX_STRING_TOKENS}
};

static const permission_t *Authorized(const char *command, int rights)
{
    for (size_t i = 0; i < ARRAY_LEN(permissions); ++i) {
        if (!Q_stricmp(command, permissions[i].cmd)) {
            return (permissions[i].mask & rights) ? &permissions[i] : NULL;
        }
    }
    return NULL;
}

int SV_AdminAllowed(const char *command, int rights)
{
    return Authorized(command, rights) != NULL;
}

static int NameMatches(const client_t *cl, const char *clean)
{
    char name[MAX_NAME_LENGTH];
    Com_SanitizeName(cl->name, name, sizeof(name));
    return !Q_stricmp(Q_CleanStr(name), clean);
}

static client_t *Target(const char *arg, int byName)
{
    int slot = Number(arg, svs.iNumClients - 1);
    for (int i = 0; i < svs.iNumClients; ++i) {
        client_t *cl = &svs.clients[i];
        if (cl->state < CS_CONNECTED || cl->netchan.remoteAddress.type == NA_LOOPBACK) {
            continue;
        }
        if (byName ? NameMatches(cl, arg) : slot == i) {
            return cl;
        }
    }
    return NULL;
}

static rule_t *Rules(action_t action)
{
    switch (action) {
    case PROTECT: case UNPROTECT: case PROTECTED:
        return protectedNames;
    case BAN_NAME: case UNBAN_NAME: case LIST_NAMES:
        return bannedNames;
    default:
        return filters;
    }
}

static int ChangeRule(client_t *cl, action_t action, const char *arg)
{
    rule_t *rules = Rules(action);
    char clean[MAX_NAME_LENGTH];
    if (strlen(arg) >= sizeof(clean)) {
        return 0;
    }
    Com_SanitizeName(arg, clean, sizeof(clean));
    Q_CleanStr(clean);
    if (!*clean) {
        return 0;
    }
    rule_t *rule = FindRule(rules, clean);
    if (action == UNPROTECT || action == UNBAN_NAME || action == FILTER_REMOVE) {
        if (!rule) {
            return 0;
        }
        memset(rule, 0, sizeof(*rule));
    } else {
        if (rule || !(rule = FindRule(rules, ""))) {
            return 0;
        }
        if (action == PROTECT) {
            account_t *owner = Cmd_Argc() == 3 ? FindAccount(Cmd_Argv(2)) : sessions[cl - svs.clients].account;
            if (!owner) {
                return 0;
            }
            // Name protection alone must not grant the ability to kick players.
            for (int i = 0; i < svs.iNumClients; ++i) {
                client_t *target = &svs.clients[i];
                if (target->state >= CS_CONNECTED && sessions[i].account != owner && NameMatches(target, clean)) {
                    return 0;
                }
            }
            strcpy(rule->owner, owner->login);
        }
        strcpy(rule->name, clean);
        if (action == BAN_NAME) {
            for (int i = 0; i < svs.iNumClients; ++i) {
                client_t *target = &svs.clients[i];
                if (target->state >= CS_CONNECTED && target->netchan.remoteAddress.type != NA_LOOPBACK
                    && NameMatches(target, clean)) {
                    SV_DropClient(target, "Name unavailable");
                }
            }
        }
    }
    return 1;
}

// Bound each response to one reliable message even on a full server.
static int ListPage(client_t *cl, action_t action)
{
    int page = Cmd_Argc() == 2 ? Number(Cmd_Argv(1), SERVER_MAXBANS) : 1;
    if (page < 1) {
        return 0;
    }
    int size = action == LIST_IPS ? serverBansCount : action == ADMINS ? svs.iNumClients : ADMIN_CAPACITY;
    char text[768] = "";
    int seen = 0;
    for (int i = 0; i < size; ++i) {
        char item[80];
        if (action == LIST_IPS) {
            if (serverBans[i].isexception) {
                continue;
            }
            snprintf(item, sizeof(item), "%s/%d", NET_AdrToString(serverBans[i].ip), serverBans[i].subnet);
        } else if (action == ADMINS) {
            if (!sessions[i].account) {
                continue;
            }
            snprintf(item, sizeof(item), "#%d %s", i, sessions[i].account->login);
        } else {
            const rule_t *rule = &Rules(action)[i];
            if (!*rule->name) {
                continue;
            }
            strcpy(item, rule->name);
        }
        if (seen++ / 10 == page - 1) {
            Q_strcat(text, sizeof(text), *text ? ", " : "");
            Q_strcat(text, sizeof(text), item);
        }
    }
    Reply(cl, *text ? text : "No entries on this page.");
    return 1;
}

static int SafeArgs(const permission_t *p)
{
    int args = Cmd_Argc() - 1;
    if (args < p->minArgs || args > p->maxArgs || strpbrk(Cmd_Cmd(), ";\r\n")
        || strstr(Cmd_Cmd(), "//") || strstr(Cmd_Cmd(), "/*")) {
        return 0;
    }
    for (int i = 1; i <= args; ++i) {
        const unsigned char *s = (const unsigned char *)Cmd_Argv(i);
        if (!*s) {
            return 0;
        }
        for (; *s; ++s) {
            if (*s < 32 || *s == 127 || *s == '"' || *s == '\\') {
                return 0;
            }
        }
    }
    return 1;
}

static int Ban(action_t action, const char *arg)
{
    char command[256];
    const char *reason = Cmd_ArgsFrom(2);
    byte address[16];
    if (strlen(reason) >= MAX_REASON_LENGTH) {
        return 0;
    }
    if (action == BAN_ID) {
        client_t *target = Target(arg, 0);
        if (!target || (target->netchan.remoteAddress.type != NA_IP && target->netchan.remoteAddress.type != NA_IP6)) {
            return 0;
        }
        arg = NET_AdrToString(target->netchan.remoteAddress);
    } else if (inet_pton(AF_INET, arg, address) != 1 && inet_pton(AF_INET6, arg, address) != 1) {
        return 0;
    }
    // Use the existing permanent server ban list and its exception checks.
    snprintf(command, sizeof(command), "%s %s %s", action == UNBAN_IP ? "bandel" : "banaddr", arg, reason);
    Cmd_ExecuteString(command);
    return 1;
}

static int Dispatch(client_t *cl, action_t action)
{
    const char *arg = Cmd_Argv(1);
    client_t *target;
    char command[MAX_STRING_CHARS];

    switch (action) {
    case PROTECTED: case LIST_IPS: case LIST_NAMES: case FILTER_LIST: case ADMINS:
        return ListPage(cl, action);
    case PROTECT: case UNPROTECT: case BAN_NAME: case UNBAN_NAME: case FILTER_ADD: case FILTER_REMOVE:
        return ChangeRule(cl, action, arg);
    case MAP:
        if (*arg == '/' || strlen(arg) >= MAX_QPATH - 14 || strstr(arg, "..")
            || arg[strspn(arg, ADMIN_CHARS "/")]) {
            return 0;
        }
        snprintf(command, sizeof(command), "map %s\n", arg);
        Cbuf_AddText(command);
        break;
    case RESTART:
        Cbuf_AddText("restart\n");
        break;
    case GAMETYPE:
        if (Number(arg, GT_MAX_GAME_TYPE - 1) < 1) {
            return 0;
        }
        Cvar_SetLatched("g_gametype", arg);
        break;
    case FRAGS: case TIME_LIMIT:
        if (Number(arg, 32767) < 0) {
            return 0;
        }
        Cvar_Set(action == FRAGS ? "fraglimit" : "timelimit", arg);
        break;
    case KICK_NAME: case KICK_ID:
        target = Target(arg, action == KICK_NAME);
        if (!target || strlen(Cmd_ArgsFrom(2)) >= MAX_REASON_LENGTH) {
            return 0;
        }
        SV_KickClientForReason(target, Cmd_Argc() > 2 ? Cmd_ArgsFrom(2) : NULL);
        break;
    case BAN_IP: case BAN_ID: case UNBAN_IP:
        return Ban(action, arg);
    case MUTE:
        target = Target(arg, 0);
        if (!target) {
            return 0;
        }
        session_t *session = &sessions[target - svs.clients];
        session->muted = !session->muted;
        Reply(cl, session->muted ? "Chat disabled." : "Chat enabled.");
        return 1;
    case RCON:
        // Only this scope can supply an arbitrary operator command. Execute
        // after packet processing, as a map change can invalidate cl.
        if (strlen(Cmd_ArgsFrom(1)) + 2 > sizeof(command)) {
            return 0;
        }
        snprintf(command, sizeof(command), "%s\n", Cmd_ArgsFrom(1));
        Cbuf_AddText(command);
        break;
    }
    return 1;
}

int SV_AdminClientCommand(client_t *cl, int clientOK)
{
    const char *cmd = Cmd_Argv(0);
    if (!Q_stricmp(cmd, "sv_setadminrights") || !Q_stricmpn(cmd, "sv_admin_", 9)) {
        return 1;
    }
    if (Q_stricmpn(cmd, "ad_", 3)) {
        if ((!Q_stricmp(cmd, "say") || !Q_stricmp(cmd, "say_team") || !Q_stricmp(cmd, "dmmessage"))
            && (Com_HasAdminCredentials(Cmd_Cmd()) || (count && BlockChat(cl)))) {
            Reply(cl, "Chat blocked.");
            return 1;
        }
        return 0;
    }
    // Only the legacy encoder needs the original reliable command bytes.
#ifdef LEGACY_PROTOCOL
    if (!cl->compat)
#endif
    {
        SV_AdminWipe(cl->lastClientCommandString, sizeof(cl->lastClientCommandString));
    }
    // Always consume the reserved namespace, even when disabled or flooded.
    int active = clientOK && sv.state == SS_GAME && cl->state == CS_ACTIVE;
    if (!Q_stricmp(cmd, "ad_login")) {
        if (active) {
            if (!count) {
                Reply(cl, "Admin login is disabled (no admin accounts loaded).");
                Com_DPrintf("Admin: client %d attempted ad_login while admin login is disabled.\n", (int)(cl - svs.clients));
            } else {
                Login(cl);
            }
        }
        SV_AdminWipe(Cmd_Argv(2), strlen(Cmd_Argv(2)));
        SV_AdminWipe(Cmd_Cmd(), strlen(Cmd_Cmd()));
        return 1;
    }
    if (!active) {
        return 1;
    }
    if (!count) {
        Reply(cl, "Admin system is disabled (no admin accounts loaded).");
        return 1;
    }
    if (!Q_stricmp(cmd, "ad_logout") && Cmd_Argc() == 1) {
        int wasLoggedIn = sessions[cl - svs.clients].account != NULL;
        Logout(cl);
        Reply(cl, "Logged out.");
        if (wasLoggedIn) {
            Com_Printf("Admin: client %d logged out.\n", (int)(cl - svs.clients));
        }
        if (!SV_AdminNameAllowed(cl, cl->name)) {
            SV_DropClient(cl, "Name unavailable");
        }
    } else {
        const account_t *a = sessions[cl - svs.clients].account;
        const permission_t *p = a ? Authorized(cmd, a->rights) : NULL;
        if (!p) {
            Reply(cl, "Permission denied.");
        } else if (!SafeArgs(p) || !Dispatch(cl, p->action)) {
            Reply(cl, "Invalid arguments or unavailable target.");
        }
    }
    return 1;
}
