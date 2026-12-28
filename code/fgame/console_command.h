/*
 * Queue a complete server console command onto the engine command buffer,
 * guaranteeing a trailing line break so consecutive commands cannot merge
 * onto a single command line.
 */
#pragma once

#include <cstddef>
#include <cstring>
#include <string>

template <typename SendFn>
inline void G_SendServerConsoleCommand(const char *command, SendFn&& send)
{
    if (!command || !command[0]) {
        return;
    }

    const size_t len = std::strlen(command);
    if (command[len - 1] == '\n' || command[len - 1] == '\r') {
        send(command);
        return;
    }

    std::string terminated;
    terminated.reserve(len + 1);
    terminated.append(command, len);
    terminated.push_back('\n');
    send(terminated.c_str());
}
