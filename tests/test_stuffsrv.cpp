/*
 * Regression tests for G_SendServerConsoleCommand and Cbuf_AddText/Cbuf_Execute
 * (issue #187: consecutive stuffsrv calls merging onto a single command line).
 */

#include "../code/fgame/console_command.h"
#include "../code/qcommon/qcommon.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition);       \
            std::abort();                                                                      \
        }                                                                                      \
    } while (false)

extern "C" {
cvar_t *com_cl_running     = nullptr;
cvar_t *com_sv_running     = nullptr;
int     cvar_modifiedFlags = 0;

#ifdef ZONE_DEBUG
void *Z_TagMallocDebug(int size, int, const char *, const char *, int)
{
    return std::malloc(size);
}
#else
void *Z_TagMalloc(int size, int)
{
    return std::malloc(size);
}
#endif

void Z_Free(void *ptr)
{
    std::free(ptr);
}

char *CopyString(const char *in)
{
    const size_t len = std::strlen(in) + 1;
    char        *out = static_cast<char *>(std::malloc(len));
    if (out) {
        std::memcpy(out, in, len);
    }
    return out;
}

long FS_ReadFile(const char *, void **buffer)
{
    if (buffer) {
        *buffer = nullptr;
    }
    return 0;
}

void FS_FreeFile(void *) {}

void QDECL FS_Printf(fileHandle_t, const char *, ...) {}

char *Cvar_VariableString(const char *)
{
    static char empty[] = "";
    return empty;
}

qboolean Cvar_Command(void)
{
    return qfalse;
}

void Cvar_CompleteCvarName(const char *, int) {}

qboolean CL_GameCommand(void)
{
    return qfalse;
}

qboolean SV_GameCommand(void)
{
    return qfalse;
}

void CL_ForwardCommandToServer(const char *) {}

int Com_Filter(const char *, const char *, int)
{
    return 0;
}

void Field_CompleteFilename(const char *, const char *, const char *, qboolean, qboolean) {}
} // extern "C"

static std::vector<std::string> g_sayMessages;

static void TestSay_f(void)
{
    g_sayMessages.emplace_back(Cmd_Args());
}

static void ResetMessages()
{
    g_sayMessages.clear();
}

static void TestConsecutiveStuffsrvRepro()
{
    ResetMessages();
    G_SendServerConsoleCommand("say This is the first message", Cbuf_AddText);
    G_SendServerConsoleCommand("say This is the second message", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 2);
    CHECK(g_sayMessages[0] == "This is the first message");
    CHECK(g_sayMessages[1] == "This is the second message");
}

static void TestMultipleBackToBackCommands()
{
    ResetMessages();
    G_SendServerConsoleCommand("say first", Cbuf_AddText);
    G_SendServerConsoleCommand("say second", Cbuf_AddText);
    G_SendServerConsoleCommand("say third", Cbuf_AddText);
    G_SendServerConsoleCommand("say fourth", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 4);
    CHECK(g_sayMessages[0] == "first");
    CHECK(g_sayMessages[1] == "second");
    CHECK(g_sayMessages[2] == "third");
    CHECK(g_sayMessages[3] == "fourth");
}

static void TestPreTerminatedCommands()
{
    std::vector<std::string> captured;
    auto capture = [&](const char *cmd) { captured.emplace_back(cmd); };

    G_SendServerConsoleCommand("say first\n", capture);
    G_SendServerConsoleCommand("say second\r", capture);
    G_SendServerConsoleCommand("say third\r\n", capture);

    CHECK(captured.size() == 3);
    CHECK(captured[0] == "say first\n");
    CHECK(captured[1] == "say second\r");
    CHECK(captured[2] == "say third\r\n");

    ResetMessages();
    G_SendServerConsoleCommand("say first\n", Cbuf_AddText);
    G_SendServerConsoleCommand("say second\r", Cbuf_AddText);
    G_SendServerConsoleCommand("say third\r\n", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 3);
    CHECK(g_sayMessages[0] == "first");
    CHECK(g_sayMessages[1] == "second");
    CHECK(g_sayMessages[2] == "third");
}

static void TestEmptyAndNullInputs()
{
    int calls = 0;
    auto count = [&](const char *) { ++calls; };

    G_SendServerConsoleCommand(nullptr, count);
    G_SendServerConsoleCommand("", count);
    CHECK(calls == 0);

    ResetMessages();
    G_SendServerConsoleCommand(nullptr, Cbuf_AddText);
    G_SendServerConsoleCommand("", Cbuf_AddText);
    G_SendServerConsoleCommand("say valid", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 1);
    CHECK(g_sayMessages[0] == "valid");
}

static void TestSemicolonSeparatedCommands()
{
    ResetMessages();
    G_SendServerConsoleCommand("say first; say second", Cbuf_AddText);
    G_SendServerConsoleCommand("say third", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 3);
    CHECK(g_sayMessages[0] == "first");
    CHECK(g_sayMessages[1] == "second");
    CHECK(g_sayMessages[2] == "third");
}

static void TestCasesWhereSemicolonWouldFail()
{
    // Unclosed double quote
    ResetMessages();
    G_SendServerConsoleCommand("say \"unterminated", Cbuf_AddText);
    G_SendServerConsoleCommand("say second", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 2);
    CHECK(g_sayMessages[0] == "unterminated");
    CHECK(g_sayMessages[1] == "second");

    // Trailing // comment
    ResetMessages();
    G_SendServerConsoleCommand("say first // comment", Cbuf_AddText);
    G_SendServerConsoleCommand("say second", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 2);
    CHECK(g_sayMessages[0] == "first");
    CHECK(g_sayMessages[1] == "second");

    // Trailing semicolon
    ResetMessages();
    G_SendServerConsoleCommand("say first;", Cbuf_AddText);
    G_SendServerConsoleCommand("say second", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 2);
    CHECK(g_sayMessages[0] == "first");
    CHECK(g_sayMessages[1] == "second");
}

static void TestPercentSpecifiers()
{
    ResetMessages();
    G_SendServerConsoleCommand("say 100% %s %n", Cbuf_AddText);
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 1);
    CHECK(g_sayMessages[0] == "100% %s %n");
}

static void TestAtomicOverflowGuard()
{
    // Matches MAX_CMD_BUFFER in code/qcommon/cmd.c.
    constexpr size_t kMaxCmdBuffer = 128 * 1024;
    const char      *cmd           = "say overflow";
    const size_t     cmdLen        = std::strlen(cmd);
    const size_t     fillLen       = kMaxCmdBuffer - 1 - cmdLen;
    std::string      filler(fillLen, '\n');

    ResetMessages();
    Cbuf_AddText(filler.c_str());

    // Without the trailing '\n', cmd would fit (cursize + cmdLen == kMaxCmdBuffer - 1).
    // With the trailing '\n' sent atomically, cursize + cmdLen + 1 == kMaxCmdBuffer,
    // which Cbuf_AddText rejects (>= maxsize) so no unterminated command enters the buffer.
    G_SendServerConsoleCommand(cmd, Cbuf_AddText);
    Cbuf_Execute(0);
    CHECK(g_sayMessages.empty());

    // Subsequent commands still work normally after the buffer is drained.
    G_SendServerConsoleCommand("say after", Cbuf_AddText);
    Cbuf_Execute(0);
    CHECK(g_sayMessages.size() == 1);
    CHECK(g_sayMessages[0] == "after");
}

int main()
{
    Cbuf_Init();
    Cmd_Init();
    Cmd_AddCommand("say", TestSay_f);

    TestConsecutiveStuffsrvRepro();
    TestMultipleBackToBackCommands();
    TestPreTerminatedCommands();
    TestEmptyAndNullInputs();
    TestSemicolonSeparatedCommands();
    TestCasesWhereSemicolonWouldFail();
    TestPercentSpecifiers();
    TestAtomicOverflowGuard();

    std::printf("test_stuffsrv passed\n");
    return 0;
}
