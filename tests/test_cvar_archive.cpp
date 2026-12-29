#include "../code/qcommon/cvar_archive.h"
#include "../code/qcommon/qcommon.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

extern "C" {
cvar_t *com_cl_running = nullptr;
cvar_t *com_sv_running = nullptr;
int cvar_modifiedFlags = 0;

#ifdef ZONE_DEBUG
void *Z_TagMallocDebug(int size, int, const char *, const char *, int) { return std::malloc(size); }
#else
void *Z_TagMalloc(int size, int) { return std::malloc(size); }
#endif
void Z_Free(void *ptr) { std::free(ptr); }
char *CopyString(const char *in)
{
    char *result = static_cast<char *>(std::malloc(std::strlen(in) + 1));
    if (result) std::strcpy(result, in);
    return result;
}
long FS_ReadFile(const char *, void **buffer)
{
    if (buffer) *buffer = nullptr;
    return 0;
}
void FS_FreeFile(void *) {}
void QDECL FS_Printf(fileHandle_t, const char *, ...) {}
char *Cvar_VariableString(const char *)
{
    static char empty[] = "";
    return empty;
}
qboolean Cvar_Command(void) { return qfalse; }
void Cvar_CompleteCvarName(const char *, int) {}
qboolean CL_GameCommand(void) { return qfalse; }
qboolean SV_GameCommand(void) { return qfalse; }
void CL_ForwardCommandToServer(const char *) {}
int Com_Filter(const char *, const char *, int) { return 0; }
void Field_CompleteFilename(const char *, const char *, qboolean, qboolean) {}
}

static std::map<std::string, std::string> values;
static int unexpectedCommands = 0;

static void Set_f()
{
    CHECK(Cmd_Argc() == 3);
    values[Cmd_Argv(1)] = Cmd_Argv(2);
}

static void SetHex_f()
{
    CHECK(Cmd_Argc() == 3);
    char name[4096], value[4096];
    CHECK(Cvar_ArchiveDecodeName(Cmd_Argv(1), name, sizeof(name)));
    CHECK(Cvar_ArchiveDecodeHex(Cmd_Argv(2), value, sizeof(value)));
    values[name] = value;
}

static void Unexpected_f() { ++unexpectedCommands; }

static void Append(void *context, const char *text, size_t length)
{
    static_cast<std::string *>(context)->append(text, length);
}

int main()
{
    const std::string tricky = "Synthetic \"quoted\"; quit\nnext";
    const std::string literal = "folder\\item;part//tail";
    const std::vector<std::string> names = {
        "ui_theme", "s_volume", "cl_name", "Odd Name", "com_maxfps", "cl_alpha", "empty"
    };
    const std::vector<std::string> data = {
        literal, "0.5", tricky, "spaced name", "144", "first", ""
    };
    cvarArchiveEntry_t entries[7];
    for (size_t i = 0; i < names.size(); ++i) {
        entries[i] = {names[i].c_str(), data[i].c_str()};
    }

    std::string generated;
    CHECK(Cvar_ArchiveWrite(entries, names.size(), Append, &generated) == 0);
    std::reverse(entries, entries + names.size());
    std::string regenerated;
    CHECK(Cvar_ArchiveWrite(entries, names.size(), Append, &regenerated) == 0);
    CHECK(generated == regenerated);
    CHECK(generated.find("// Client\nseta cl_alpha \"first\"\n") != std::string::npos);
    CHECK(generated.find("// Audio\nseta s_volume \"0.5\"\n") != std::string::npos);
    CHECK(generated.find("setahex cl_name ") != std::string::npos);
    CHECK(generated.find("setahex @") != std::string::npos); // unusual names are encoded
    CHECK(generated.find("setahex ") != std::string::npos);
    CHECK(generated.find("\"quoted\"") == std::string::npos);
    CHECK(generated.find("// Other\n") != std::string::npos);

    std::FILE *fixture = std::tmpfile();
    CHECK(fixture != nullptr);
    CHECK(std::fwrite(generated.data(), 1, generated.size(), fixture) == generated.size());
    std::rewind(fixture);
    std::string reloaded(generated.size(), '\0');
    CHECK(std::fread(&reloaded[0], 1, reloaded.size(), fixture) == reloaded.size());
    std::fclose(fixture);

    Cbuf_Init();
    Cmd_AddCommand("seta", Set_f);
    Cmd_AddCommand("setahex", SetHex_f);
    Cmd_AddCommand("quit", Unexpected_f);
    Cbuf_AddText("seta manual \"retained\"\n");
    Cbuf_AddText(reloaded.c_str());
    Cbuf_Execute(0);
    CHECK(unexpectedCommands == 0);
    CHECK(values.size() == names.size() + 1);
    CHECK(values["manual"] == "retained");
    for (size_t i = 0; i < names.size(); ++i) {
        CHECK(values[names[i]] == data[i]);
    }

    char decoded[8];
    CHECK(Cvar_ArchiveDecodeHex("-", decoded, sizeof(decoded)) && decoded[0] == 0);
    CHECK(!Cvar_ArchiveDecodeHex("0", decoded, sizeof(decoded)));
    CHECK(!Cvar_ArchiveDecodeHex("zz", decoded, sizeof(decoded)));
    CHECK(!Cvar_ArchiveDecodeHex("00", decoded, sizeof(decoded)));
    CHECK(!Cvar_ArchiveDecodeHex("41424344", decoded, 4));
    CHECK(Cvar_ArchiveDecodeName("cl_name", decoded, sizeof(decoded)));
    CHECK(std::strcmp(decoded, "cl_name") == 0);
    CHECK(!Cvar_ArchiveDecodeName("@", decoded, sizeof(decoded)));

    const std::string oversized(9000, 'x');
    const cvarArchiveEntry_t tooLong = {"long_value", oversized.c_str()};
    std::string skippedOutput;
    CHECK(Cvar_ArchiveWrite(&tooLong, 1, Append, &skippedOutput) == 1);
    CHECK(skippedOutput.find("seta") == std::string::npos);
    return 0;
}
