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

#include "chatfilter.h"
#include <algorithm>
#include <charconv>
#include "g_local.h"
#include "player.h"

namespace
{
ChatFilter filter;
int fileRevision;

bool ValidPath(const char *filename)
{
    // Opening a package or native module for writing is a fatal engine error.
    const std::string_view path(filename);
    return !path.empty() && path.size() < MAX_QPATH && path.front() != '/' && path.find("..") == path.npos
        && path.find_first_of("\\:\r\n") == path.npos && !COM_CompareExtension(filename, ".pk3")
        && !COM_CompareExtension(filename, ".qvm") && !COM_CompareExtension(filename, DLL_EXT)
        && path.find(DLL_EXT ".") == path.npos;
}

void LoadFilter(bool force = false)
{
    if (!force && fileRevision == g_chatFilterFile->modificationCount) {
        return;
    }

    fileRevision = g_chatFilterFile->modificationCount;
    filter = {};
    const char *path = g_chatFilterFile->string;
    if (!ValidPath(path)) {
        if (*path) {
            gi.Printf("Invalid g_chatFilterFile path. Chat filtering disabled.\n");
        }
        return;
    }

    void *data = nullptr;
    const long length = gi.FS_ReadFile(path, &data, qtrue);
    if (data) {
        if (length > 0) {
            filter.Load({static_cast<const char *>(data), static_cast<size_t>(length)});
        }
        gi.FS_FreeFile(data);
    }
}

void UpdateFilter(bool add)
{
    if (gi.Argc() != 2) {
        gi.Printf("Usage: %s <word>\n", gi.Argv(0));
        return;
    }

    const char *path = g_chatFilterFile->string;
    if (!ValidPath(path)) {
        gi.Printf("Set g_chatFilterFile to a relative file path first.\n");
        return;
    }

    ChatFilter updated = filter;
    const bool changed = add ? updated.Add(gi.Argv(1)) : updated.Remove(gi.Argv(1));
    if (!changed) {
        gi.Printf("Chat filter unchanged. Entry is invalid, already present or missing.\n");
        return;
    }

    const auto contents = updated.Save();
    // Check open separately so removing the last entry can save a zero-byte file.
    const fileHandle_t file = gi.FS_FOpenFileWrite(path);
    if (!file) {
        gi.Printf("Could not open %s for writing.\n", path);
        return;
    }
    const auto written = gi.FS_Write(contents.data(), contents.size(), file);
    gi.FS_FCloseFile(file);
    if (written != contents.size()) {
        gi.Printf("Could not save chat filter to %s.\n", path);
        return;
    }
    filter = std::move(updated);
    gi.Printf("Chat filter saved to %s.\n", path);
}

bool ParseNumber(std::string_view text, int& number)
{
    const char *end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, number);
    return result.ec == std::errc{} && result.ptr == end && number >= 0;
}

void ListFilter()
{
    constexpr int maxPages = 20;
    int page = 1;
    if (gi.Argc() > 2 || (gi.Argc() == 2 && !ParseNumber(gi.Argv(1), page)) || page < 1 || page > maxPages) {
        gi.Printf("Usage: listchatfilter [1-20]\n");
        return;
    }

    const auto& words = filter.Words();
    const size_t perPage = std::max<size_t>(20, (words.size() + maxPages - 1) / maxPages);
    const size_t start = (page - 1) * perPage;
    gi.Printf("Chat filter page %d (%zu entries total)\n", page, words.size());
    size_t index = 0;
    for (const auto& word : words) {
        if (index >= start + perPage) {
            break;
        }
        if (index >= start) {
            gi.Printf("%zu. %s\n", index + 1, word.c_str());
        }
        ++index;
    }
}

void SetMute(bool taunt, bool unmute)
{
    int slot;
    const int argc = gi.Argc();
    const std::string_view value = gi.Argv(2);
    if (argc < 2 || argc > (unmute ? 2 : 3) || !ParseNumber(gi.Argv(1), slot) || slot >= game.maxclients
        || (argc == 3 && value != "0" && value != "1")) {
        gi.Printf("Usage: %s <clientnum>%s\n", gi.Argv(0), unmute ? "" : " [0|1]");
        return;
    }

    auto& ent = g_entities[slot];
    if (!ent.inuse || !ent.client || !ent.entity || !ent.entity->IsSubclassOfPlayer()) {
        gi.Printf("Client %d is not connected.\n", slot);
        return;
    }

    auto& state = static_cast<Player *>(ent.entity)->m_chat;
    bool& muted = taunt ? state.m_bTauntMuted : state.m_bChatMuted;
    muted = !unmute && (argc == 3 ? value == "1" : !muted);
    gi.Printf("Client %d %s %s.\n", slot, taunt ? "taunts" : "chat", muted ? "muted" : "unmuted");
}

const struct {
    const char *name;
    void (*run)();
} commands[] = {
    {"dischat",          [] { SetMute(false, false); }},
    {"undischat",        [] { SetMute(false, true); }},
    {"mutetaunt",        [] { SetMute(true, false); }},
    {"unmutetaunt",      [] { SetMute(true, true); }},
    {"chatfilteradd",    [] { UpdateFilter(true); }},
    {"chatfilterremove", [] { UpdateFilter(false); }},
    {"listchatfilter",   ListFilter},
};
} // namespace

void G_InitChatFilter()
{
    for (const auto& command : commands) {
        gi.AddCommand(command.name, nullptr);
    }
    LoadFilter(true);
}

bool G_ChatFilterCommand(const char *cmd)
{
    for (const auto& command : commands) {
        if (!Q_stricmp(cmd, command.name)) {
            LoadFilter();
            command.run();
            return true;
        }
    }
    return false;
}

bool G_AllowChat(Player& player, const char *text)
{
    LoadFilter();

    const int limit = g_badchatlimit->integer;
    switch (player.m_chat.CheckText(filter, text, limit)) {
    case ChatResult::Allow:
        return true;
    case ChatResult::Warn:
        gi.SendServerCommand(
            player.entnum, "print \"" HUD_MESSAGE_CHAT_WHITE "Message blocked. Warning %d/%d.\n\"",
            player.m_chat.m_iBadChatWarnings, limit
        );
        break;
    case ChatResult::Kick:
        gi.DropClient(player.entnum, "Kicked for violating the chat filter");
        break;
    case ChatResult::Muted:
        break;
    }
    return false;
}
