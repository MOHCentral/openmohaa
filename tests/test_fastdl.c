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
// Exercise the real map download startup with in-memory file and curl handles.
#include "../code/client/cl_fastdl.c"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed: %s\n", #condition); \
        exit(1); \
    } \
} while (0)

clientStatic_t     cls;
clientConnection_t clc;
curlImport_t       curlImport;

static char                   handle;
static CURLoption             rejected;
static curl_xferinfo_callback progress;
static void                  *progressData;
static int                    opens, closes, deletes, releases, starts;

int Q_stricmpn(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
void QDECL Com_Printf(const char *fmt, ...) {}
void Cvar_Set(const char *name, const char *value) {}
void Cvar_SetValue(const char *name, float value) {}
void UI_AbortLoad(void) {}

size_t QDECL Com_sprintf(char *dest, size_t size, const char *fmt, ...)
{
    va_list args;
    int     length;
    va_start(args, fmt);
    length = vsnprintf(dest, size, fmt, args);
    va_end(args);
    return (size_t)length;
}

fileHandle_t FS_FOpenFileWrite_HomeData(const char *path)
{
    CHECK(strcmp(path, "level.pk3.tmp") == 0);
    opens++;
    return 1;
}

void FS_FCloseFile(fileHandle_t file) { CHECK(file == 1); closes++; }
void FS_Remove_HomeData(const char *path) { CHECK(strcmp(path, "level.pk3.tmp") == 0); deletes++; }
size_t FS_Write(const void *data, size_t length, fileHandle_t file) { return length; }

static CURL *Init(void) { return (CURL *)&handle; }
static void Release(CURL *curl) { CHECK(curl == Init()); releases++; }

static CURLM *StartMulti(void)
{
    starts++;
    return NULL;
}

static CURLcode SetOption(CURL *curl, CURLoption option, ...)
{
    va_list args;
    CHECK(curl == Init());

    va_start(args, option);
    if (option == CURLOPT_XFERINFOFUNCTION) {
        progress = va_arg(args, curl_xferinfo_callback);
    } else if (option == CURLOPT_XFERINFODATA) {
        progressData = va_arg(args, void *);
    } else if (option == CURLOPT_NOPROGRESS) {
        CHECK(va_arg(args, long) == 0L);
    }
    va_end(args);
    return option == rejected ? CURLE_BAD_FUNCTION_ARGUMENT : CURLE_OK;
}

static void CheckFailure(CURLoption option)
{
    rejected = option;
    progress = NULL;
    progressData = NULL;
    opens = closes = deletes = releases = starts = 0;
    CHECK(!CL_FD_StartDownload());
    CHECK(opens == 1 && closes == 1 && deletes == 1 && releases == 1);
    CHECK(!s_fdCurl && !s_fdCurlM && !s_fdFile && !s_fdActive && !starts);
}

int main(void)
{
    curlImport.qcurl_easy_init    = Init;
    curlImport.qcurl_easy_cleanup = Release;
    curlImport.qcurl_easy_setopt  = SetOption;
    curlImport.qcurl_multi_init   = StartMulti;
    strcpy(s_fdUrl, "https://example.invalid/level.pk3");
    strcpy(s_fdLocalName, "level.pk3");

#if LIBCURL_VERSION_NUM >= 0x075500
    CheckFailure(CURLOPT_PROTOCOLS_STR);
    CheckFailure(CURLOPT_REDIR_PROTOCOLS_STR);
#else
    CheckFailure(CURLOPT_PROTOCOLS);
    CheckFailure(CURLOPT_REDIR_PROTOCOLS);
#endif
    CheckFailure(CURLOPT_XFERINFOFUNCTION);
    CheckFailure(CURLOPT_XFERINFODATA);
    // Reject the last required option after recording the actual callback.
    CheckFailure(CURLOPT_NOPROGRESS);
    CHECK(progress && progressData == s_fdLocalName);
    CHECK(progress(progressData, 0, 0, 0, 0) == 0 && s_fdLastProgressPct == -1);
    CHECK(progress(progressData, 100, 25, 0, 0) == 0 && s_fdLastProgressPct == 25);
    CHECK(progress(progressData, 1, FASTDL_MAX_DOWNLOAD_BYTES, 0, 0) == 0 && s_fdLastProgressPct == 100);
    CHECK(progress(progressData, FASTDL_MAX_DOWNLOAD_BYTES, FASTDL_MAX_DOWNLOAD_BYTES, 0, 0) == 0);
    CHECK(progress(progressData, FASTDL_MAX_DOWNLOAD_BYTES + 1, 0, 0, 0) == 1 && s_fdSizeExceeded);
    s_fdSizeExceeded = qfalse;
    CHECK(progress(progressData, 0, FASTDL_MAX_DOWNLOAD_BYTES + 1, 0, 0) == 1 && s_fdSizeExceeded);
    return 0;
}
