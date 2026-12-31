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

// Added in OPM
//  Keep block comments within a command and apply comment filtering only to votes.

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
static int                      g_injectedCount = 0;

static void TestSay_f(void)
{
    g_sayMessages.emplace_back(Cmd_Args());
}

static void TestInjected_f(void)
{
    ++g_injectedCount;
}

static void Reset()
{
    g_sayMessages.clear();
    g_injectedCount = 0;
}

static void TestBlockCommentDoesNotSplitCommand()
{
    Reset();
    Cbuf_AddText("say hello /* comment */ injected_cmd\n");
    Cbuf_Execute(0);

    CHECK(g_injectedCount == 0);
    CHECK(g_sayMessages.size() == 1);
    CHECK(g_sayMessages[0] == "hello injected_cmd");
}

static void TestSemicolonStillSplitsAfterBlockComment()
{
    Reset();
    Cbuf_AddText("/* comment */ say hello; say world\n");
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 2);
    CHECK(g_sayMessages[0] == "hello");
    CHECK(g_sayMessages[1] == "world");
}

static void TestQuotedCommentPreservedAndSemicolonSplits()
{
    Reset();
    Cbuf_AddText("say \"/* literal */\"; say after\n");
    Cbuf_Execute(0);

    CHECK(g_sayMessages.size() == 2);
    CHECK(g_sayMessages[0] == "/* literal */");
    CHECK(g_sayMessages[1] == "after");
}

static void TestMultilineBlockCommentStaysSingleCommand()
{
    Reset();
    Cbuf_AddText("say a /* line1\ninjected_cmd */ injected_cmd\n");
    Cbuf_Execute(0);

    CHECK(g_injectedCount == 0);
    CHECK(g_sayMessages.size() == 1);
    CHECK(g_sayMessages[0] == "a injected_cmd");
}

static void TestVoteMarkersRejectWholeProposal()
{
    for (const char *command : {
             "callvote 1 \"https://example.com/stock\"",
             "CallVote 1 \"Blue/*Team\"",
             "callvote 1 \"Blue*/Team\"",
             "callvote kick \"Alpha//Bravo\"",
             "callvote \"map/*\" dm/mohdm1",
         }) {
        Cmd_TokenizeString(command);
        Cmd_Args_Sanitize();

        CHECK(Cmd_Argc() == 1);
        CHECK(Q_stricmp(Cmd_Argv(0), "callvote") == 0);
        CHECK(Cmd_Argv(1)[0] == '\0');
        CHECK(Cmd_Args()[0] == '\0');
    }

    Cmd_TokenizeString("callvote 1 \"Blue  Team\"");
    Cmd_Args_Sanitize();
    CHECK(Cmd_Argc() == 3);
    CHECK(std::strcmp(Cmd_Argv(2), "Blue  Team") == 0);

    Cmd_TokenizeString("callvote map dm/mohdm1");
    Cmd_Args_Sanitize();
    CHECK(Cmd_Argc() == 3);
    CHECK(std::strcmp(Cmd_Argv(2), "dm/mohdm1") == 0);
}

static void TestNonCallvoteCommentsUntouched()
{
    Cmd_TokenizeString("say \"line\nnext\rlast\"");
    Cmd_Args_Sanitize();
    CHECK(std::strcmp(Cmd_Argv(1), "line next last") == 0);

    Cmd_TokenizeString("say \"check https://example.com /* ok */\"");
    Cmd_Args_Sanitize();

    CHECK(Cmd_Argc() == 2);
    CHECK(std::strcmp(Cmd_Argv(1), "check https://example.com /* ok */") == 0);
}

int main()
{
    Cbuf_Init();
    Cmd_Init();
    Cmd_AddCommand("say", TestSay_f);
    Cmd_AddCommand("injected_cmd", TestInjected_f);

    TestBlockCommentDoesNotSplitCommand();
    TestSemicolonStillSplitsAfterBlockComment();
    TestQuotedCommentPreservedAndSemicolonSplits();
    TestMultilineBlockCommentStaysSingleCommand();
    TestVoteMarkersRejectWholeProposal();
    TestNonCallvoteCommentsUntouched();

    std::printf("test_cmd_comment_injection passed\n");
    return 0;
}
