/*
===========================================================================
Copyright (C) 2024-2026 the OpenMoHAA team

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

// cl_discord_security.h -- Validation and sanitization helpers for Discord RPC

#pragma once

#include "../qcommon/q_shared.h"
#include <ctype.h>
#include <stddef.h>
#include <string.h>

static inline qboolean CL_DiscordStrCaseEq(const char *a, size_t aLen, const char *lit)
{
    size_t i;
    size_t litLen = strlen(lit);

    if (aLen != litLen) {
        return qfalse;
    }

    for (i = 0; i < aLen; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)lit[i])) {
            return qfalse;
        }
    }

    return qtrue;
}

static inline qboolean CL_DiscordHasSuffixCase(const char *a, size_t aLen, const char *suffix)
{
    size_t i;
    size_t sufLen = strlen(suffix);

    if (aLen < sufLen) {
        return qfalse;
    }

    for (i = 0; i < sufLen; i++) {
        if (tolower((unsigned char)a[aLen - sufLen + i]) != tolower((unsigned char)suffix[i])) {
            return qfalse;
        }
    }

    return qtrue;
}

static inline qboolean CL_DiscordParseIPv4(const char *host, size_t len, unsigned int outOctets[4])
{
    size_t       i = 0;
    unsigned int octets[4];
    int          part = 0;

    for (part = 0; part < 4; part++) {
        unsigned int val    = 0;
        int          digits = 0;

        if (i >= len || !isdigit((unsigned char)host[i])) {
            return qfalse;
        }

        while (i < len && isdigit((unsigned char)host[i])) {
            val = val * 10u + (unsigned int)(host[i] - '0');
            if (val > 255u) {
                return qfalse;
            }
            digits++;
            if (digits > 3) {
                return qfalse;
            }
            i++;
        }

        octets[part] = val;
        if (part < 3) {
            if (i >= len || host[i] != '.') {
                return qfalse;
            }
            i++;
        }
    }

    if (i != len) {
        return qfalse;
    }

    if (outOctets) {
        for (part = 0; part < 4; part++) {
            outOctets[part] = octets[part];
        }
    }

    return qtrue;
}

static inline qboolean CL_DiscordIsAllNumericOrDot(const char *host, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        if (!isdigit((unsigned char)host[i]) && host[i] != '.') {
            return qfalse;
        }
    }

    return len > 0 ? qtrue : qfalse;
}

static inline qboolean CL_DiscordParseIPv6(const char *host, size_t len, unsigned int groups[8])
{
    size_t       i            = 0;
    int          groupCount   = 0;
    int          compressPos  = -1;
    unsigned int head[8]      = {0};
    int          headCount    = 0;
    unsigned int tail[8]      = {0};
    int          tailCount    = 0;
    qboolean     hasEmbedded4 = qfalse;
    unsigned int v4[4]        = {0};

    if (len < 2 || len > 45) {
        return qfalse;
    }

    if (host[0] == ':') {
        if (host[1] != ':') {
            return qfalse;
        }
        compressPos = 0;
        i           = 2;
        if (i == len) {
            memset(groups, 0, sizeof(unsigned int) * 8);
            return qtrue;
        }
    }

    while (i < len) {
        size_t       segStart = i;
        unsigned int val      = 0;
        int          hexCount = 0;
        qboolean     sawDot   = qfalse;

        while (i < len && host[i] != ':') {
            unsigned char ch = (unsigned char)host[i];
            if (ch == '.') {
                sawDot = qtrue;
                break;
            }
            if (!isxdigit(ch)) {
                return qfalse;
            }
            val <<= 4;
            if (ch >= '0' && ch <= '9') {
                val |= (unsigned int)(ch - '0');
            } else if (ch >= 'a' && ch <= 'f') {
                val |= (unsigned int)(ch - 'a' + 10);
            } else {
                val |= (unsigned int)(ch - 'A' + 10);
            }
            hexCount++;
            if (hexCount > 4) {
                return qfalse;
            }
            i++;
        }

        if (sawDot) {
            if (!CL_DiscordParseIPv4(host + segStart, len - segStart, v4)) {
                return qfalse;
            }
            hasEmbedded4 = qtrue;
            i            = len;
            if (compressPos < 0) {
                if (headCount != 6) {
                    return qfalse;
                }
                head[headCount++] = (v4[0] << 8) | v4[1];
                head[headCount++] = (v4[2] << 8) | v4[3];
            } else {
                if (tailCount + 2 > 7) {
                    return qfalse;
                }
                tail[tailCount++] = (v4[0] << 8) | v4[1];
                tail[tailCount++] = (v4[2] << 8) | v4[3];
            }
            break;
        }

        if (hexCount == 0) {
            return qfalse;
        }

        if (compressPos < 0) {
            if (headCount >= 8) {
                return qfalse;
            }
            head[headCount++] = val;
        } else {
            if (tailCount >= 8) {
                return qfalse;
            }
            tail[tailCount++] = val;
        }

        if (i == len) {
            break;
        }

        /* host[i] == ':' */
        if (i + 1 < len && host[i + 1] == ':') {
            if (compressPos >= 0) {
                return qfalse;
            }
            compressPos = headCount;
            i += 2;
            if (i == len) {
                break;
            }
        } else {
            i++;
            if (i == len) {
                return qfalse;
            }
        }
    }

    (void)hasEmbedded4;
    groupCount = headCount + tailCount;
    if (compressPos < 0) {
        if (groupCount != 8) {
            return qfalse;
        }
        memcpy(groups, head, sizeof(unsigned int) * 8);
    } else {
        int zeros = 8 - groupCount;
        int k;
        if (zeros < 1) {
            return qfalse;
        }
        memset(groups, 0, sizeof(unsigned int) * 8);
        for (k = 0; k < headCount; k++) {
            groups[k] = head[k];
        }
        for (k = 0; k < tailCount; k++) {
            groups[headCount + zeros + k] = tail[k];
        }
    }

    return qtrue;
}

static inline qboolean CL_DiscordIsAllZeroOrLoopbackIPv6(const char *host, size_t len)
{
    unsigned int groups[8];
    int          i;
    qboolean     allZero = qtrue;

    if (!CL_DiscordParseIPv6(host, len, groups)) {
        return qtrue;
    }

    for (i = 0; i < 8; i++) {
        if (groups[i] != 0) {
            allZero = qfalse;
            break;
        }
    }
    if (allZero) {
        return qtrue;
    }

    /* ::1 loopback */
    allZero = qtrue;
    for (i = 0; i < 7; i++) {
        if (groups[i] != 0) {
            allZero = qfalse;
            break;
        }
    }
    if (allZero && groups[7] == 1u) {
        return qtrue;
    }

    /* IPv4-mapped (::ffff:a.b.c.d) or IPv4-compatible (::a.b.c.d) loopback/unspecified */
    allZero = qtrue;
    for (i = 0; i < 5; i++) {
        if (groups[i] != 0) {
            allZero = qfalse;
            break;
        }
    }
    if (allZero && (groups[5] == 0xFFFFu || groups[5] == 0x0000u)) {
        unsigned int firstOctet = (groups[6] >> 8) & 0xFFu;
        if (firstOctet == 0u || firstOctet == 127u) {
            return qtrue;
        }
    }

    return qfalse;
}

static inline qboolean CL_DiscordValidatePort(const char *portStr, size_t portLen)
{
    size_t       i;
    unsigned int port = 0;

    if (portLen == 0 || portLen > 5) {
        return qfalse;
    }

    for (i = 0; i < portLen; i++) {
        if (!isdigit((unsigned char)portStr[i])) {
            return qfalse;
        }
        port = port * 10u + (unsigned int)(portStr[i] - '0');
    }

    return (port >= 1u && port <= 65535u) ? qtrue : qfalse;
}

static inline qboolean CL_DiscordValidateJoinDestination(
    const char *destination, char *outSanitized, size_t outSize
)
{
    size_t      len;
    size_t      i;
    const char *hostStart = NULL;
    size_t      hostLen   = 0;
    const char *portStart = NULL;
    size_t      portLen   = 0;
    qboolean    isIPv6    = qfalse;

    if (outSanitized && outSize > 0) {
        outSanitized[0] = '\0';
    }

    if (!destination || !outSanitized || outSize < 2) {
        return qfalse;
    }

    len = strlen(destination);
    if (len == 0 || len > 127 || len >= outSize) {
        return qfalse;
    }

    if (destination[0] == '-') {
        return qfalse;
    }

    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)destination[i];
        if (ch <= 0x20 || ch >= 0x7F) {
            return qfalse;
        }
        if (ch == '"' || ch == '\'' || ch == ';' || ch == '/' || ch == '\\' || ch == '%' || ch == '$' || ch == '`') {
            return qfalse;
        }
    }

    if (destination[0] == '[') {
        const char *closeBracket = (const char *)memchr(destination, ']', len);
        size_t      afterIdx;

        if (!closeBracket || closeBracket == destination + 1) {
            return qfalse;
        }

        isIPv6    = qtrue;
        hostStart = destination + 1;
        hostLen   = (size_t)(closeBracket - hostStart);
        afterIdx  = (size_t)(closeBracket - destination) + 1;

        if (afterIdx < len) {
            if (destination[afterIdx] != ':') {
                return qfalse;
            }
            portStart = destination + afterIdx + 1;
            portLen   = len - (afterIdx + 1);
            if (!CL_DiscordValidatePort(portStart, portLen)) {
                return qfalse;
            }
        }
    } else {
        const char *colon = (const char *)memchr(destination, ':', len);
        if (colon) {
            if (memchr(colon + 1, ':', len - (size_t)(colon + 1 - destination)) != NULL) {
                return qfalse;
            }
            hostStart = destination;
            hostLen   = (size_t)(colon - destination);
            portStart = colon + 1;
            portLen   = len - (hostLen + 1);
            if (!CL_DiscordValidatePort(portStart, portLen)) {
                return qfalse;
            }
        } else {
            hostStart = destination;
            hostLen   = len;
        }
    }

    if (isIPv6) {
        unsigned int groups[8];
        if (!CL_DiscordParseIPv6(hostStart, hostLen, groups)) {
            return qfalse;
        }
        if (CL_DiscordIsAllZeroOrLoopbackIPv6(hostStart, hostLen)) {
            return qfalse;
        }
    } else {
        qboolean hasAlnum = qfalse;
        unsigned int v4[4];

        if (hostLen < 1 || hostLen > 120) {
            return qfalse;
        }
        if (hostStart[0] == '.' || hostStart[0] == '-' || hostStart[hostLen - 1] == '.' || hostStart[hostLen - 1] == '-') {
            return qfalse;
        }

        for (i = 0; i < hostLen; i++) {
            unsigned char ch = (unsigned char)hostStart[i];
            if (isalnum(ch)) {
                hasAlnum = qtrue;
            } else if (ch == '.') {
                if (i + 1 < hostLen && hostStart[i + 1] == '.') {
                    return qfalse;
                }
            } else if (ch != '-') {
                return qfalse;
            }
        }

        if (!hasAlnum) {
            return qfalse;
        }

        if (CL_DiscordStrCaseEq(hostStart, hostLen, "localhost")
            || CL_DiscordHasSuffixCase(hostStart, hostLen, ".localhost")
            || CL_DiscordStrCaseEq(hostStart, hostLen, "loopback")
            || CL_DiscordStrCaseEq(hostStart, hostLen, "bot")) {
            return qfalse;
        }

        if (CL_DiscordIsAllNumericOrDot(hostStart, hostLen)) {
            if (!CL_DiscordParseIPv4(hostStart, hostLen, v4)) {
                return qfalse;
            }
            if (v4[0] == 0u || v4[0] == 127u) {
                return qfalse;
            }
        }
    }

    memcpy(outSanitized, destination, len);
    outSanitized[len] = '\0';
    return qtrue;
}

static inline void CL_DiscordSanitizeText(const char *input, char *out, size_t outSize)
{
    size_t   srcIdx   = 0;
    size_t   dstIdx   = 0;
    qboolean pendingSpace = qfalse;

    if (!out || outSize == 0) {
        return;
    }

    out[0] = '\0';
    if (!input || outSize == 1) {
        return;
    }

    while (input[srcIdx] != '\0' && dstIdx < outSize - 1) {
        unsigned char ch = (unsigned char)input[srcIdx];

        if (ch == '^' && input[srcIdx + 1] != '\0') {
            unsigned char next = (unsigned char)input[srcIdx + 1];
            if (next != '^' && next > 0x20 && next < 0x7F) {
                srcIdx += 2;
                continue;
            }
        }

        if (ch < 0x20 || ch >= 0x7F) {
            if (ch == '\t' || ch == '\r' || ch == '\n') {
                if (dstIdx > 0) {
                    pendingSpace = qtrue;
                }
            }
            srcIdx++;
            continue;
        }

        if (ch == ' ') {
            if (dstIdx > 0) {
                pendingSpace = qtrue;
            }
            srcIdx++;
            continue;
        }

        if (pendingSpace) {
            if (dstIdx >= outSize - 2) {
                break;
            }
            out[dstIdx++] = ' ';
            pendingSpace  = qfalse;
        }

        out[dstIdx++] = (char)ch;
        srcIdx++;
    }

    out[dstIdx] = '\0';
}

static inline qboolean CL_DiscordSanitizeMapKey(const char *mapname, char *out, size_t outSize)
{
    const char *base;
    const char *p;
    size_t      len;
    size_t      i;

    if (!out || outSize == 0) {
        return qfalse;
    }
    out[0] = '\0';

    if (!mapname || !mapname[0] || outSize < 2) {
        return qfalse;
    }

    if (strstr(mapname, "..") != NULL) {
        return qfalse;
    }

    base = mapname;
    for (p = mapname; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }

    len = strlen(base);
    if (len >= 4 && CL_DiscordHasSuffixCase(base, len, ".bsp")) {
        len -= 4;
    }

    if (len == 0 || len >= outSize) {
        return qfalse;
    }

    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)base[i];
        if (!isalnum(ch) && ch != '_' && ch != '-') {
            out[0] = '\0';
            return qfalse;
        }
        out[i] = (char)tolower(ch);
    }

    out[len] = '\0';
    return qtrue;
}

static inline qboolean CL_DiscordSanitizeCdnUrl(const char *url, char *out, size_t outSize)
{
    size_t len;
    size_t prefixLen = 0;
    size_t i;

    if (!out || outSize == 0) {
        return qfalse;
    }
    out[0] = '\0';

    if (!url || !url[0] || outSize < 10) {
        return qfalse;
    }

    len = strlen(url);
    if (len >= 8 && CL_DiscordStrCaseEq(url, 8, "https://")) {
        prefixLen = 8;
    } else if (len >= 7 && CL_DiscordStrCaseEq(url, 7, "http://")) {
        prefixLen = 7;
    } else {
        return qfalse;
    }

    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)url[i];
        if (ch <= 0x20 || ch >= 0x7F || ch == '"' || ch == '\'') {
            return qfalse;
        }
    }

    while (len > prefixLen && url[len - 1] == '/') {
        len--;
    }

    if (len <= prefixLen || url[prefixLen] == '/' || len >= outSize) {
        return qfalse;
    }

    memcpy(out, url, len);
    out[len] = '\0';
    return qtrue;
}

static inline void CL_DiscordFormatUserDisplay(
    const char *username, const char *discriminator, char *out, size_t outSize
)
{
    char cleanName[128];
    char cleanDisc[32];

    if (!out || outSize == 0) {
        return;
    }
    out[0] = '\0';

    CL_DiscordSanitizeText(username, cleanName, sizeof(cleanName));
    if (!cleanName[0]) {
        const char *fallback = "Unknown user";
        size_t      copyLen  = strlen(fallback);
        if (copyLen >= outSize) {
            copyLen = outSize - 1;
        }
        memcpy(out, fallback, copyLen);
        out[copyLen] = '\0';
        return;
    }

    CL_DiscordSanitizeText(discriminator, cleanDisc, sizeof(cleanDisc));
    if (cleanDisc[0] && strcmp(cleanDisc, "0") != 0 && strcmp(cleanDisc, "0000") != 0) {
        size_t nameLen = strlen(cleanName);
        size_t discLen = strlen(cleanDisc);
        size_t pos     = 0;

        if (nameLen >= outSize) {
            nameLen = outSize - 1;
        }
        memcpy(out, cleanName, nameLen);
        pos = nameLen;

        if (pos + 1 < outSize) {
            out[pos++] = '#';
            if (discLen > outSize - 1 - pos) {
                discLen = outSize - 1 - pos;
            }
            memcpy(out + pos, cleanDisc, discLen);
            pos += discLen;
        }
        out[pos] = '\0';
    } else {
        size_t copyLen = strlen(cleanName);
        if (copyLen >= outSize) {
            copyLen = outSize - 1;
        }
        memcpy(out, cleanName, copyLen);
        out[copyLen] = '\0';
    }
}
