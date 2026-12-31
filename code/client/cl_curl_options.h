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
===========================================================================
*/
#pragma once

#ifdef CURL_IGNORE_DEPRECATION
#define CL_CURL_LEGACY_OPTIONS CURL_IGNORE_DEPRECATION
#else
#define CL_CURL_LEGACY_OPTIONS(statements) statements
#endif

// Added in OPM
//  The runtime libcurl may predate the headers used for the build.
static inline CURLcode CL_SetHttpProtocols(CURL *curl, CURLcode (*setOption)(CURL *, CURLoption, ...))
{
    CURLcode result;
    const long protocols = CURLPROTO_HTTP | CURLPROTO_HTTPS;

#if LIBCURL_VERSION_NUM >= 0x075500
    result = setOption(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    if (result == CURLE_OK) {
        result = setOption(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    }
    if (result != CURLE_UNKNOWN_OPTION) {
        return result;
    }
#endif

    // Retry both options together on libcurl versions before 7.85.0.
    CL_CURL_LEGACY_OPTIONS(
        result = setOption(curl, CURLOPT_PROTOCOLS, protocols);
        if (result == CURLE_OK) {
            result = setOption(curl, CURLOPT_REDIR_PROTOCOLS, protocols);
        }
    )
    return result;
}

#undef CL_CURL_LEGACY_OPTIONS
