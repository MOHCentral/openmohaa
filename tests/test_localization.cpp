#include "../code/corepp/tiki.h"
#include "../code/sys/win_localization.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

const char translations[] = R"(
{ "alpha beta gamma" "eins zwei drei" }
{ "exceptionally long" "un mot" }
{ "east west" "ouest" }
{ "red orange blue" "uno dos\ntres cuatro" }
{ "Notify &&& is ready" "Informer &&& est pret" }
{ "From &&& went with &&& this morning" "De &&& est parti avec &&& ce matin" }
{ "Pair &&& &&&!" "Paire &&& et &&&!" }
{ "A &&& with &&&!" "B &&& et &&&!" }
)"
    "{ \"more caf\xc3\xa9\" \"d\xc3\xa9j\xc3\xa0 vu\" }\n";

cvar_t developerValue = {};

void ExpectTranslation(const char *input, const char *expected)
{
    const char *actual = Sys_LV_CL_ConvertString(input);
    if (std::strcmp(actual, expected) != 0) {
        std::fprintf(stderr, "Input [%s]\nExpected [%s]\nActual [%s]\n", input, expected, actual);
        std::abort();
    }
}

void ExpectFallback(const char *input)
{
    if (Sys_LV_CL_ConvertString(input) != input) {
        std::fprintf(stderr, "Expected the original string [%s]\n", input);
        std::abort();
    }
}

} // namespace

// Supply one in-memory localization file to the production Tiki parser.
extern "C" {

cvar_t *developer = &developerValue;

char **FS_ListFilteredFiles(const char *, const char *, const char *, qboolean, int *count, qboolean)
{
    static char name[] = "localization_test.txt";
    static char *names[] = {name, nullptr};
    *count = 1;
    return names;
}

void FS_FreeFileList(char **) {}

#ifdef ZONE_DEBUG
void *Z_MallocDebug(int size, const char *, const char *, int)
#else
void *Z_Malloc(int size)
#endif
{
    return std::calloc(1, size);
}

void Z_Free(void *ptr)
{
    std::free(ptr);
}

int TIKI_ReadFileEx(const char *name, void **buffer, qboolean)
{
    if (std::strcmp(name, "global/localization_test.txt") != 0) {
        return -1;
    }
    *buffer = const_cast<char *>(translations);
    return sizeof(translations) - 1;
}

void TIKI_FreeFile(void *) {}

void *TIKI_Alloc(size_t size)
{
    return std::malloc(size);
}

void TIKI_Free(void *ptr)
{
    std::free(ptr);
}

void TIKI_DPrintf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    std::abort();
}

void TIKI_Error(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    std::abort();
}

} // extern "C"

int main()
{
    ExpectFallback("alpha\nbeta gamma");
    Sys_InitLocalization();

    ExpectTranslation("alpha beta gamma", "eins zwei drei");
    ExpectTranslation("alpha\nbeta\ngamma", "eins\nzwei\ndrei");
    ExpectTranslation("\n\talpha\nbeta gamma\r\n", "\n\teins\nzwei drei\r\n");
    ExpectTranslation("exceptionally\nlong", "un\nmot");
    ExpectTranslation("east\nwest", "ouest");
    ExpectTranslation("red orange blue", "uno dos\ntres cuatro");
    ExpectTranslation("red\norange\nblue", "uno dos\ntres cuatro");
    ExpectTranslation("more\ncaf\xc3\xa9", "d\xc3\xa9j\xc3\xa0\nvu");

    ExpectTranslation("Notify Ava Lee is ready", "Informer Ava Lee est pret");
    ExpectTranslation("\nNotify\nAva\nLee is\nready\n", "\nInformer\nAva\nLee est\npret\n");
    ExpectTranslation("Notify Ava\nLee is ready", "Informer Ava\nLee est pret");
    ExpectTranslation("From Ali went with Bea this morning", "De Ali est parti avec Bea ce matin");
    ExpectTranslation("From\nAli went\nwith Bea this\nmorning\n", "De\nAli est\nparti avec Bea ce\nmatin\n");
    ExpectTranslation("Pair Al\ni Bea!", "Paire Al\ni et Bea!");
    ExpectTranslation("A x\nwith y with z!", "B x\nwith y et z!");
    ExpectFallback("From Ali went\nwith Bea at noon");

    std::string argument(1005, 'x');
    argument[600] = '\n';
    const std::string input = "Notify " + argument + " is ready";
    const std::string expected = "Informer " + argument + " est pret";
    ExpectTranslation(input.c_str(), expected.c_str());
    const std::string oversized = input + '\n';
    ExpectFallback(oversized.c_str());

    ExpectFallback("");
    ExpectFallback("missing\ntranslation");
    Sys_ShutLocalization();
    ExpectFallback("alpha\nbeta gamma");
}
