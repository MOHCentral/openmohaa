/*
 * Regression test for NULL dereference when creating .xdgMigrationRefused
 * fails in Sys_ShouldUseLegacyHomePath (ioquake/ioq3@d145e393).
 */

#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif

#include "../code/qcommon/qcommon.h"
#include "../code/sys/sys_local.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(condition)                                                                   \
    do {                                                                                   \
        if (!(condition)) {                                                                \
            fprintf(stderr, "Check failed at line %d: %s (errno=%d)\n",                    \
                __LINE__, #condition, errno);                                              \
            _exit(__LINE__ & 0x7f ? (__LINE__ & 0x7f) : 1);                                \
        }                                                                                  \
    } while (0)

cvar_t *com_homepath = NULL;

char *Cvar_VariableString(const char *var_name)
{
    (void)var_name;
    static char empty[] = "";
    return empty;
}

void FS_Remove(const char *osPath)
{
    (void)osPath;
}

char *Sys_BinaryPath(void)
{
    static char empty[] = "";
    return empty;
}

int Com_FilterPath(const char *filter, const char *name, int casesensitive)
{
    (void)filter;
    (void)name;
    (void)casesensitive;
    return 0;
}

char *FS_BuildOSPath(const char *base, const char *game, const char *qpath)
{
    (void)base;
    (void)game;
    (void)qpath;
    static char empty[] = "";
    return empty;
}

qboolean FS_CreatePath(const char *OSPath)
{
    (void)OSPath;
    return qfalse;
}

void Sys_Print(const char *msg)
{
    (void)msg;
}

unsigned int CON_LogRead(char *out, unsigned int outSize)
{
    (void)out;
    (void)outSize;
    return 0;
}

Q_NO_RETURN void Sys_SigHandler(int sig)
{
    (void)sig;
    _exit(126);
}

char *CopyString(const char *in)
{
    size_t len = strlen(in) + 1;
    char  *out = malloc(len);
    if (out) {
        memcpy(out, in, len);
    }
    return out;
}

#ifdef ZONE_DEBUG
void *Z_MallocDebug(int size, const char *label, const char *file, int line)
{
    (void)label;
    (void)file;
    (void)line;
    return calloc(1, (size_t)size);
}
#else
void *Z_Malloc(int size)
{
    return calloc(1, (size_t)size);
}
#endif

void Z_Free(void *ptr)
{
    free(ptr);
}

static void RunSubtest(const char *binDir, const char *homeDir, const char *xdgDir,
    const char *legacyDir, int makeReadOnly)
{
    pid_t pid;
    int   status = 0;

    fflush(stdout);
    fflush(stderr);

    pid = fork();
    CHECK(pid >= 0);

    if (pid == 0) {
        char refusedPath[MAX_OSPATH];
        char *result;
        int  len;

        CHECK(setenv("PATH", binDir, 1) == 0);
        CHECK(setenv("DESKTOP_SESSION", "gnome", 1) == 0);
        CHECK(unsetenv("FLATPAK_ID") == 0);
        CHECK(unsetenv("XDG_DATA_HOME") == 0);
        CHECK(unsetenv("XDG_STATE_HOME") == 0);
        CHECK(setenv("HOME", homeDir, 1) == 0);
        CHECK(setenv("XDG_CONFIG_HOME", xdgDir, 1) == 0);

        result = Sys_DefaultHomeConfigPath();
        CHECK(result != NULL);
        CHECK(strcmp(result, legacyDir) == 0);

        len = snprintf(refusedPath, sizeof(refusedPath), "%s/.xdgMigrationRefused", legacyDir);
        CHECK(len > 0 && len < (int)sizeof(refusedPath));

        if (makeReadOnly && geteuid() != 0) {
            CHECK(access(refusedPath, F_OK) != 0);
        } else {
            CHECK(access(refusedPath, F_OK) == 0);
        }

        _exit(0);
    }

    CHECK(waitpid(pid, &status, 0) == pid);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (WIFSIGNALED(status)) {
            fprintf(stderr, "Subtest (readOnly=%d) crashed with signal %d\n",
                makeReadOnly, WTERMSIG(status));
        } else {
            fprintf(stderr, "Subtest (readOnly=%d) failed with exit code %d\n",
                makeReadOnly, WEXITSTATUS(status));
        }
        exit(1);
    }
}

int main(void)
{
    char  tmpl[] = "/tmp/omohaa-xdg-test-XXXXXX";
    char *tmpRoot;
    char  binDir[MAX_OSPATH];
    char  zenityPath[MAX_OSPATH];
    char  xdgDir[MAX_OSPATH];
    char  homeRo[MAX_OSPATH];
    char  legacyRo[MAX_OSPATH];
    char  refusedRo[MAX_OSPATH];
    char  homeRw[MAX_OSPATH];
    char  legacyRw[MAX_OSPATH];
    char  refusedRw[MAX_OSPATH];
    FILE *script;

    tmpRoot = mkdtemp(tmpl);
    CHECK(tmpRoot != NULL);

    CHECK(snprintf(binDir, sizeof(binDir), "%s/bin", tmpRoot) < (int)sizeof(binDir));
    CHECK(snprintf(zenityPath, sizeof(zenityPath), "%s/zenity", binDir) < (int)sizeof(zenityPath));
    CHECK(snprintf(xdgDir, sizeof(xdgDir), "%s/xdg", tmpRoot) < (int)sizeof(xdgDir));
    CHECK(snprintf(homeRo, sizeof(homeRo), "%s/home_ro", tmpRoot) < (int)sizeof(homeRo));
    CHECK(snprintf(legacyRo, sizeof(legacyRo), "%s/.openmohaa", homeRo) < (int)sizeof(legacyRo));
    CHECK(snprintf(refusedRo, sizeof(refusedRo), "%s/.xdgMigrationRefused", legacyRo) < (int)sizeof(refusedRo));
    CHECK(snprintf(homeRw, sizeof(homeRw), "%s/home_rw", tmpRoot) < (int)sizeof(homeRw));
    CHECK(snprintf(legacyRw, sizeof(legacyRw), "%s/.openmohaa", homeRw) < (int)sizeof(legacyRw));
    CHECK(snprintf(refusedRw, sizeof(refusedRw), "%s/.xdgMigrationRefused", legacyRw) < (int)sizeof(refusedRw));

    CHECK(mkdir(binDir, 0755) == 0);
    script = fopen(zenityPath, "w");
    CHECK(script != NULL);
    CHECK(fputs("#!/bin/sh\nexit 1\n", script) != EOF);
    CHECK(fclose(script) == 0);
    CHECK(chmod(zenityPath, 0755) == 0);

    CHECK(mkdir(homeRo, 0755) == 0);
    CHECK(mkdir(legacyRo, 0755) == 0);
    if (geteuid() != 0) {
        CHECK(chmod(legacyRo, 0555) == 0);
    }

    CHECK(mkdir(homeRw, 0755) == 0);
    CHECK(mkdir(legacyRw, 0755) == 0);

    RunSubtest(binDir, homeRo, xdgDir, legacyRo, 1);
    RunSubtest(binDir, homeRw, xdgDir, legacyRw, 0);

    if (geteuid() != 0) {
        chmod(legacyRo, 0755);
    }
    unlink(refusedRo);
    unlink(refusedRw);
    rmdir(legacyRo);
    rmdir(homeRo);
    rmdir(legacyRw);
    rmdir(homeRw);
    unlink(zenityPath);
    rmdir(binDir);
    rmdir(tmpRoot);

    printf("test_xdg_migration passed\n");
    return 0;
}
