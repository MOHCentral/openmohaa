/*
 * Format a chat line within the protocol's 150-byte text limit, leaving
 * space for the newline and terminator before copying client-supplied text.
 */
#pragma once

#include <cstddef>
#include <cstdio>
#include <cstring>

inline void G_FormatChatText(
    char *text, size_t textSize, const char *name, const char *args,
    const char *command, bool team, bool arg0)
{
    if (!text || textSize < 2) {
        return;
    }

    constexpr size_t maxChatLength = 150;
    const size_t maxLength = textSize - 2 < maxChatLength ? textSize - 2 : maxChatLength;
    std::snprintf(text, maxLength + 1, team ? "(%s): " : "%s: ", name ? name : "");
    size_t length = std::strlen(text);

    const auto append = [&](const char *source, size_t sourceLength) {
        if (length < maxLength && source) {
            const size_t remaining = maxLength - length;
            const size_t count = sourceLength < remaining ? sourceLength : remaining;
            std::memcpy(text + length, source, count);
            length += count;
            text[length] = '\0';
        }
    };

    if (arg0) {
        if (command) {
            append(command, std::strlen(command));
        }
        append(" ", 1);
    }

    if (args) {
        size_t argsLength = std::strlen(args);
        if (!arg0 && argsLength && args[0] == '"') {
            ++args;
            --argsLength;
            if (argsLength) {
                --argsLength;
            }
        }
        append(args, argsLength);
    }

    text[length++] = '\n';
    text[length] = '\0';
}
