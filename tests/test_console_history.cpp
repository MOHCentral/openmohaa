#include "../code/uilib/console_history_store.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

int main()
{
    ConsoleHistoryStore history;
    CHECK(history.Add("cmdlist"));
    CHECK(!history.Add("cmdlist"));
    CHECK(history.Add("seta com_maxfps 144"));
    CHECK(history.Add("set s_volume 0.5"));

    // Synthetic entries that could contain chat, credentials, or multiple
    // commands never enter the serialized history.
    CHECK(!history.Add("say hello"));
    CHECK(!history.Add("rcon secret"));
    CHECK(!history.Add("connect 192.0.2.1"));
    CHECK(!history.Add("seta rconpassword secret"));
    CHECK(!history.Add("seta com_maxfps 144; say secret"));
    CHECK(!history.Add("seta com_maxfps 144\nquit"));
    CHECK(!history.Add("seta com_maxfps \"144\""));
    CHECK(!history.Add("seta com_maxfps 1e4"));
    CHECK(!history.Add("seta com_maxfps 1 // comment"));
    CHECK(!history.Add(std::string(200, 'a')));

    const std::string serialized = history.Serialize();
    CHECK(serialized.find("secret") == std::string::npos);
    CHECK(serialized.find("say") == std::string::npos);
    std::FILE *fixture = std::tmpfile();
    CHECK(fixture != nullptr);
    CHECK(std::fwrite(serialized.data(), 1, serialized.size(), fixture) == serialized.size());
    std::rewind(fixture);
    std::string reloaded(serialized.size(), '\0');
    CHECK(std::fread(&reloaded[0], 1, reloaded.size(), fixture) == reloaded.size());
    std::fclose(fixture);
    ConsoleHistoryStore restarted;
    CHECK(restarted.Load(reloaded));
    CHECK(restarted.Entries() == history.Entries());

    ConsoleHistoryStore untrusted;
    CHECK(untrusted.Load(
        "OpenMoHAA console history v1\n"
        "cmdlist\n"
        "say leaked text\n"
        "cmdlist\n"
        "seta s_volume 0.25\n"
        "rcon secret\n"
        "seta com_maxfps 200")); // trailing partial entry
    CHECK(untrusted.Entries().size() == 2);
    CHECK(untrusted.Entries()[0] == "cmdlist");
    CHECK(untrusted.Entries()[1] == "seta s_volume 0.25");
    CHECK(!untrusted.Load(std::string(ConsoleHistoryStore::MaxFileBytes + 1, 'x')));
    CHECK(untrusted.Entries().empty());
    CHECK(!untrusted.Load("cmdlist\n"));

    for (int i = 0; i < 30; ++i) {
        CHECK(history.Add("seta com_maxfps " + std::to_string(i + 60)));
    }
    CHECK(history.Entries().size() == ConsoleHistoryStore::MaxEntries);
    CHECK(history.Entries().front() == "seta com_maxfps 70");
    CHECK(history.Entries().back() == "seta com_maxfps 89");
    CHECK(history.Serialize().size() < ConsoleHistoryStore::MaxFileBytes);

    const std::string profile = ConsoleHistoryStore::ProfilePath("player.cfg");
    CHECK(profile == ConsoleHistoryStore::ProfilePath("player.cfg"));
    CHECK(profile != ConsoleHistoryStore::ProfilePath("other.cfg"));
    CHECK(profile.find("player") == std::string::npos);
    CHECK(ConsoleHistoryStore::ProfilePath("../../escape.cfg").find("..") == std::string::npos);
    return 0;
}
