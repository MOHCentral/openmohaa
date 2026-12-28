/*
 * Stream the full payload of a connectionless "print" packet in chunks that
 * stay under Com_Printf's MAXPRINTMSG buffer limit instead of truncating at
 * MSG_ReadString's MAX_STRING_CHARS limit.
 */
#pragma once

#include "../qcommon/qcommon.h"

#include <cstddef>
#include <cstring>

template <typename EmitFn>
inline void CL_ProcessConnectionlessPrint(
    msg_t *msg,
    char *serverMessage,
    size_t serverMessageSize,
    EmitFn &&emit,
    size_t maxChunkBytes = MAX_STRING_CHARS - 1)
{
    static_assert(MAX_STRING_CHARS < MAXPRINTMSG,
                  "default chunk size must fit inside Com_Printf's MAXPRINTMSG buffer");

    if (serverMessage && serverMessageSize > 0) {
        serverMessage[0] = '\0';
    }

    if (!msg) {
        return;
    }

    constexpr size_t kBufferCapacity = MAX_STRING_CHARS;
    if (maxChunkBytes == 0 || maxChunkBytes >= kBufferCapacity) {
        maxChunkBytes = kBufferCapacity - 1;
    }

    char chunk[kBufferCapacity];
    size_t chunkLen = 0;
    size_t lastNewlineEnd = 0;
    size_t serverMessageLen = 0;

    for (;;) {
        int c = MSG_ReadByte(msg);
        if (c == -1 || c == 0) {
            break;
        }

        // Match MSG_ReadString's format-specifier sanitization.
        if (c == '%') {
            c = '.';
        }

        const char ch = static_cast<char>(c);

        if (serverMessage && serverMessageLen + 1 < serverMessageSize) {
            serverMessage[serverMessageLen++] = ch;
        }

        if (chunkLen == maxChunkBytes) {
            if (lastNewlineEnd > 0 && lastNewlineEnd < chunkLen) {
                const char saved = chunk[lastNewlineEnd];
                chunk[lastNewlineEnd] = '\0';
                emit(chunk);
                chunk[lastNewlineEnd] = saved;

                const size_t remainder = chunkLen - lastNewlineEnd;
                std::memmove(chunk, chunk + lastNewlineEnd, remainder);
                chunkLen = remainder;
                lastNewlineEnd = 0;
            } else {
                chunk[chunkLen] = '\0';
                emit(chunk);
                chunkLen = 0;
                lastNewlineEnd = 0;
            }
        }

        chunk[chunkLen++] = ch;
        if (ch == '\n') {
            lastNewlineEnd = chunkLen;
        }
    }

    if (serverMessage && serverMessageSize > 0) {
        serverMessage[serverMessageLen] = '\0';
    }

    if (chunkLen > 0) {
        chunk[chunkLen] = '\0';
        emit(chunk);
    }
}
