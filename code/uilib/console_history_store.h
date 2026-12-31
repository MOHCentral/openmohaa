#pragma once

#include <string>
#include <vector>

// Only commands on the explicit allowlist can reach the on-disk history.
// The store never interprets or executes a loaded line.
class ConsoleHistoryStore
{
public:
    static constexpr size_t MaxEntries = 20;
    static constexpr size_t MaxLineBytes = 160;
    static constexpr size_t MaxFileBytes = 4096;

    static bool IsPersistable(const std::string& line);
    static std::string ProfilePath(const std::string& configName);

    bool Load(const std::string& contents);
    bool Add(const std::string& line);
    std::string Serialize() const;
    const std::vector<std::string>& Entries() const { return entries_; }

private:
    std::vector<std::string> entries_;
};
