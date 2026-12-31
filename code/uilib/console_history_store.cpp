#include "console_history_store.h"

#include <cstdio>

namespace {
constexpr char Header[] = "OpenMoHAA console history v1\n";

bool IsSafeNumber(const std::string& value)
{
    if (value.empty() || value.size() > 16) {
        return false;
    }

    size_t i = value[0] == '-' ? 1 : 0;
    bool hasDigit = false;
    bool hasDot = false;
    for (; i < value.size(); ++i) {
        if (value[i] >= '0' && value[i] <= '9') {
            hasDigit = true;
        } else if (value[i] == '.' && !hasDot) {
            hasDot = true;
        } else {
            return false;
        }
    }
    return hasDigit;
}
} // namespace

bool ConsoleHistoryStore::IsPersistable(const std::string& line)
{
    if (line.empty() || line.size() > MaxLineBytes) {
        return false;
    }

    // No command separators, quoting, comments, control characters, or
    // free-form arguments. Unknown commands and chat stay in memory only.
    for (unsigned char ch : line) {
        if (ch < 32 || ch > 126 || ch == '"' || ch == '\\' || ch == ';') {
            return false;
        }
    }

    static const char *const noArgs[] = {
        "bindlist", "clear", "cmdlist", "cvarlist", "maplist", "meminfo", "path", "version"
    };
    for (const char *command : noArgs) {
        if (line == command) {
            return true;
        }
    }

    // A small set of numeric preferences is useful across restarts without
    // ever storing arbitrary cvar names or values (passwords, tokens, etc.).
    const size_t firstSpace = line.find(' ');
    if (firstSpace == std::string::npos || (line.substr(0, firstSpace) != "set" && line.substr(0, firstSpace) != "seta")) {
        return false;
    }
    const size_t secondSpace = line.find(' ', firstSpace + 1);
    if (secondSpace == std::string::npos || line.find(' ', secondSpace + 1) != std::string::npos) {
        return false;
    }

    const std::string name = line.substr(firstSpace + 1, secondSpace - firstSpace - 1);
    static const char *const numericCvars[] = {
        "com_maxfps", "r_fullscreen", "s_musicvolume", "s_volume", "sensitivity"
    };
    for (const char *cvar : numericCvars) {
        if (name == cvar) {
            return IsSafeNumber(line.substr(secondSpace + 1));
        }
    }
    return false;
}

std::string ConsoleHistoryStore::ProfilePath(const std::string& configName)
{
    // A hash keeps an arbitrary profile name out of the filesystem path.
    // FS_FOpenFile*_HomeConfig adds the engine's home config and game dirs.
    unsigned long long hash = 14695981039346656037ull;
    for (unsigned char ch : configName) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    char name[64];
    std::snprintf(name, sizeof(name), "configs/console-history-%016llx.txt", hash);
    return name;
}

bool ConsoleHistoryStore::Load(const std::string& contents)
{
    entries_.clear();
    if (contents.size() > MaxFileBytes || contents.compare(0, sizeof(Header) - 1, Header) != 0) {
        return false;
    }

    size_t start = sizeof(Header) - 1;
    while (start < contents.size()) {
        const size_t end = contents.find('\n', start);
        if (end == std::string::npos) {
            // A partial final write is ignored.
            break;
        }
        Add(contents.substr(start, end - start));
        start = end + 1;
    }
    return true;
}

bool ConsoleHistoryStore::Add(const std::string& line)
{
    if (!IsPersistable(line) || (!entries_.empty() && entries_.back() == line)) {
        return false;
    }
    entries_.push_back(line);
    if (entries_.size() > MaxEntries) {
        entries_.erase(entries_.begin());
    }
    return true;
}

std::string ConsoleHistoryStore::Serialize() const
{
    std::string result(Header);
    for (const std::string& entry : entries_) {
        result += entry;
        result += '\n';
    }
    return result;
}
