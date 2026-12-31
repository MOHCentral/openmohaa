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
// Exercise the shared download options without loading libcurl or making requests.
#define CURL_DISABLE_DEPRECATION
#include <curl/curl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../code/client/cl_curl_options.h"

static CURLoption rejectOption;
static CURLcode   rejection;
static int        calls;
static char       sequence[6];

static CURLcode SetOption(CURL *handle, CURLoption option, ...)
{
    va_list args;
    int     valid = 0;

    (void)handle;
    if (calls >= (int)sizeof(sequence) - 1) {
        return CURLE_FAILED_INIT;
    }

    va_start(args, option);
    switch (option) {
#if LIBCURL_VERSION_NUM >= 0x075500
    case CURLOPT_PROTOCOLS_STR:
    case CURLOPT_REDIR_PROTOCOLS_STR:
        sequence[calls++] = option == CURLOPT_PROTOCOLS_STR ? 'P' : 'R';
        valid = strcmp(va_arg(args, char *), "http,https") == 0;
        break;
#endif
    case CURLOPT_PROTOCOLS:
    case CURLOPT_REDIR_PROTOCOLS:
        sequence[calls++] = option == CURLOPT_PROTOCOLS ? 'p' : 'r';
        valid = va_arg(args, long) == (CURLPROTO_HTTP | CURLPROTO_HTTPS);
        break;
    default:
        break;
    }
    va_end(args);

    if (!valid) {
        return CURLE_FAILED_INIT;
    }
    return option == rejectOption ? rejection : CURLE_OK;
}

// Uppercase P/R are the string options for the request and its redirects.
// Lowercase p/r are their numeric counterparts on older runtimes.
static int Check(CURLoption option, CURLcode error, CURLcode expected, const char *order)
{
    CURLcode result;

    rejectOption = option;
    rejection    = error;
    calls        = 0;
    result       = CL_SetHttpProtocols(NULL, SetOption);
    sequence[calls] = '\0';
    if (result != expected || strcmp(sequence, order) != 0) {
        fprintf(stderr, "Expected %s (%d), got %s (%d)\n", order, expected, sequence, result);
        return 1;
    }
    return 0;
}

int main(void)
{
#if LIBCURL_VERSION_NUM >= 0x075500
    return Check(CURLOPT_LASTENTRY, CURLE_OK, CURLE_OK, "PR")
        || Check(CURLOPT_PROTOCOLS_STR, CURLE_UNKNOWN_OPTION, CURLE_OK, "Ppr")
        || Check(CURLOPT_REDIR_PROTOCOLS_STR, CURLE_UNKNOWN_OPTION, CURLE_OK, "PRpr")
        || Check(CURLOPT_PROTOCOLS_STR, CURLE_BAD_FUNCTION_ARGUMENT, CURLE_BAD_FUNCTION_ARGUMENT, "P")
        || Check(CURLOPT_REDIR_PROTOCOLS_STR, CURLE_BAD_FUNCTION_ARGUMENT, CURLE_BAD_FUNCTION_ARGUMENT, "PR");
#else
    return Check(CURLOPT_LASTENTRY, CURLE_OK, CURLE_OK, "pr")
        || Check(CURLOPT_PROTOCOLS, CURLE_BAD_FUNCTION_ARGUMENT, CURLE_BAD_FUNCTION_ARGUMENT, "p")
        || Check(CURLOPT_REDIR_PROTOCOLS, CURLE_BAD_FUNCTION_ARGUMENT, CURLE_BAD_FUNCTION_ARGUMENT, "pr");
#endif
}
