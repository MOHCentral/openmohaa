#include "sys_signals.h"

#include <fcntl.h>
#include <io.h>
#include <windows.h>

// Exercise the private control handler directly when Wine cannot deliver Break.
#include "../code/sys/con_win32.c"

static DWORD mainThread;
static volatile LONG receivedEvent = -1;
static DWORD expectedEvent = CTRL_C_EVENT;
static qboolean quitTokenized;
static HANDLE input;
static HANDLE output;
static DWORD originalMode;
static WORD originalAttributes;

#define CONTROL_EVENT_ERROR 0x10000
// A child can exit with status zero without running the engine's quit path.
#define SHUTDOWN_VERIFIED 0x20001

// The parent reports this line number even when the child has no usable stderr.
#define CHECK(condition) do { if (!(condition)) ExitProcess(__LINE__); } while (0)

static BOOL RunningUnderWine(void)
{
    return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
}

// Registered last, so the real handler gets the event after this observer.
static BOOL WINAPI ObserveEvent(DWORD event)
{
    CHECK(GetCurrentThreadId() != mainThread);
    InterlockedExchange(&receivedEvent, (LONG)event);
    return FALSE;
}

static DWORD WINAPI DeliverBreak(void *unused)
{
    (void)unused;
    ObserveEvent(CTRL_BREAK_EVENT);
    CHECK(CON_CtrlHandler(CTRL_BREAK_EVENT));
    CHECK(!CON_CtrlHandler(CTRL_BREAK_EVENT));
    return 0;
}

void QDECL Com_Printf(const char *format, ...)
{
}

void QDECL Com_Error(int code, const char *format, ...)
{
    ExitProcess(__LINE__);
}

void Field_AutoComplete(field_t *field)
{
    ExitProcess(__LINE__);
}

void Sys_SigHandler(int signal)
{
    // The control handler must not enter the CRT signal path.
    ExitProcess(__LINE__);
}

void Cmd_TokenizeString(const char *text)
{
    CHECK(GetCurrentThreadId() == mainThread);
    CHECK(InterlockedCompareExchange(&receivedEvent, -1, -1) == (LONG)expectedEvent);
    CHECK(!quitTokenized && text != NULL && text[0] == '\0');
    quitTokenized = qtrue;
}

// Replace only the engine shutdown beyond the console boundary. Check the
// calling thread, then run real console teardown before letting the child exit.
void Com_Quit_f(void)
{
    CHECK(GetCurrentThreadId() == mainThread);
    CHECK(quitTokenized);
    // Profiling final packets can re-enter the event loop before Sys_Exit.
    CHECK(CON_Input() == NULL);
    CON_Shutdown();
    CHECK(!CON_HasCtrlHandler());
    CHECK(signal(SIGINT, SIG_DFL) != Sys_SigHandler);

    if (GetFileType(input) == FILE_TYPE_PIPE) {
        DWORD written;
        char byte;
        CHECK(GetFileType(output) == FILE_TYPE_PIPE);
        CHECK(WriteFile(output, "x", 1, &written, NULL) && written == 1);
        CHECK(ReadFile(input, &byte, 1, &written, NULL) && written == 1 && byte == 'x');
    } else if (input != NULL && input != INVALID_HANDLE_VALUE) {
        CONSOLE_SCREEN_BUFFER_INFO info;
        DWORD mode;
        CHECK(GetConsoleMode(input, &mode) && mode == originalMode);
        CHECK(GetConsoleScreenBufferInfo(output, &info) && info.wAttributes == originalAttributes);
    }

    exit(SHUTDOWN_VERIFIED);
}

static void TestConsoleInput(void)
{
    char command[MAX_EDIT_LINE];
    char displayed[MAX_EDIT_LINE];
    INPUT_RECORD keys[MAX_EDIT_LINE - 1] = {0};
    INPUT_RECORD enter = {0};
    const int width = 40;
    SMALL_RECT window = {0, 0, width - 1, 4};
    COORD start = {0, 0};
    CONSOLE_SCREEN_BUFFER_INFO info;
    DWORD count;
    char *result;
    int i;

    input = GetStdHandle(STD_INPUT_HANDLE);
    output = GetStdHandle(STD_OUTPUT_HANDLE);
    originalAttributes = FOREGROUND_GREEN;
    CHECK(SetConsoleMode(input, ENABLE_PROCESSED_INPUT | ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS));
    CHECK(GetConsoleMode(input, &originalMode) && (originalMode & ENABLE_MOUSE_INPUT));
    CHECK(SetConsoleTextAttribute(output, originalAttributes));
    CHECK(SetConsoleWindowInfo(output, TRUE, &window));
    CHECK(SetConsoleCursorPosition(output, start));
    CON_Init();
    CHECK(GetConsoleMode(input, &count) && count == (originalMode & ~ENABLE_MOUSE_INPUT));

    for (i = 0; i < MAX_EDIT_LINE - 1; ++i) {
        command[i] = 'a' + i % 26;
        keys[i].EventType = KEY_EVENT;
        keys[i].Event.KeyEvent.bKeyDown = TRUE;
        keys[i].Event.KeyEvent.wRepeatCount = 1;
        keys[i].Event.KeyEvent.uChar.AsciiChar = command[i];
    }
    command[i] = '\0';
    CHECK(WriteConsoleInputA(input, keys, i, &count) && count == (DWORD)i);
    CHECK(CON_Input() == NULL);
    CHECK(ReadConsoleOutputCharacterA(output, displayed, width, start, &count) && count == (DWORD)width);
    CHECK(memcmp(displayed, command + i - (width - 1), width - 1) == 0);
    CHECK(displayed[width - 1] == ' ');
    CHECK(GetConsoleScreenBufferInfo(output, &info) && info.dwCursorPosition.X == width - 1);

    enter.EventType = KEY_EVENT;
    enter.Event.KeyEvent.bKeyDown = TRUE;
    enter.Event.KeyEvent.wRepeatCount = 1;
    enter.Event.KeyEvent.wVirtualKeyCode = VK_RETURN;
    CHECK(WriteConsoleInputA(input, &enter, 1, &count) && count == 1);
    result = CON_Input();
    CHECK(result != NULL && strcmp(result, command) == 0);
    CON_Print("^1colored");
    CHECK(GetConsoleScreenBufferInfo(output, &info) && info.wAttributes != originalAttributes);
}

static void TestDiskInput(void)
{
    static const char commands[] = "status\r\n\nfinal";
    wchar_t path[MAX_PATH], name[MAX_PATH];
    HANDLE saved = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE file;
    DWORD count = GetTempPathW(ARRAY_LEN(path), path);
    char *result;

    CHECK(count > 0 && count < ARRAY_LEN(path));
    CHECK(GetTempFileNameW(path, L"omh", 0, name));
    file = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
                       FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    CHECK(file != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(file, commands, sizeof(commands) - 1, &count, NULL) && count == sizeof(commands) - 1);
    CHECK(SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0);
    CHECK(SetStdHandle(STD_INPUT_HANDLE, file));
    CON_Init();
    result = CON_Input();
    CHECK(result && strcmp(result, "status") == 0);
    result = CON_Input();
    CHECK(result && strcmp(result, "final") == 0);
    CHECK(CON_Input() == NULL);
    CON_Shutdown();
    CHECK(SetStdHandle(STD_INPUT_HANDLE, saved));
    CHECK(CloseHandle(file));
}

static void TestRedirectedHandles(void)
{
    static const char commands[] = "tus\r\n\nnext\0tail\n";
    char *result;
    static const char expected[] = "colored output\n";
    char actual[sizeof(expected) - 1];
    HANDLE stderrHandle;
    int stderrFd;
    DWORD count;

    TestDiskInput();
    CHECK(CreatePipe(&input, &output, NULL, 0));
    CHECK(SetStdHandle(STD_INPUT_HANDLE, input));
    CHECK(SetStdHandle(STD_OUTPUT_HANDLE, output));
    CHECK(DuplicateHandle(GetCurrentProcess(), output, GetCurrentProcess(), &stderrHandle, 0,
                          FALSE, DUPLICATE_SAME_ACCESS));
    stderrFd = _open_osfhandle((intptr_t)stderrHandle, _O_BINARY);
    CHECK(stderrFd >= 0);
    CHECK(_dup2(stderrFd, _fileno(stderr)) == 0);
    _close(stderrFd);
    CHECK(_setmode(_fileno(stderr), _O_BINARY) != -1);

    CON_Init();
    CHECK(CON_Input() == NULL);
    CHECK(WriteFile(output, "sta", 3, &count, NULL) && count == 3);
    CHECK(CON_Input() == NULL);
    CHECK(WriteFile(output, commands, sizeof(commands) - 1, &count, NULL) && count == sizeof(commands) - 1);
    result = CON_Input();
    CHECK(result && strcmp(result, "status") == 0);
    result = CON_Input();
    CHECK(result && strcmp(result, "next") == 0);
    result = CON_Input();
    CHECK(result && strcmp(result, "tail") == 0);
    CHECK(CON_Input() == NULL);
    CON_Print("^1colored ^2output\n");
    CHECK(PeekNamedPipe(input, NULL, 0, NULL, &count, NULL) && count == sizeof(actual));
    CHECK(ReadFile(input, actual, sizeof(actual), &count, NULL) && count == sizeof(actual));
    CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
}

static void TestMissingHandles(void)
{
    // Cover both GetStdHandle failure values as both input and output.
    CHECK(SetStdHandle(STD_INPUT_HANDLE, INVALID_HANDLE_VALUE));
    CHECK(SetStdHandle(STD_OUTPUT_HANDLE, NULL));
    CON_Init();
    CHECK(CON_Input() == NULL);
    CON_Print("^1missing handles\n");
    CON_Shutdown();

    input = NULL;
    output = INVALID_HANDLE_VALUE;
    CHECK(SetStdHandle(STD_INPUT_HANDLE, input));
    CHECK(SetStdHandle(STD_OUTPUT_HANDLE, output));
    CON_Init();
    CHECK(CON_Input() == NULL);
    CON_Print("^2missing handles\n");
}

static void RunChild(const char *test)
{
    DWORD processIds[2];

    mainThread = GetCurrentThreadId();
    // Group zero broadcasts to the attached console. Require this private
    // console to contain just the test child before sending anything.
    CHECK(GetConsoleProcessList(processIds, 2) == 1 && processIds[0] == GetCurrentProcessId());
    CHECK(SetConsoleCtrlHandler(NULL, FALSE));

    if (strcmp(test, "console") == 0 || strcmp(test, "break") == 0) {
        TestConsoleInput();
        if (strcmp(test, "break") == 0) {
            expectedEvent = CTRL_BREAK_EVENT;
        }
    } else if (strcmp(test, "redirected") == 0) {
        TestRedirectedHandles();
    } else {
        CHECK(strcmp(test, "missing") == 0);
        TestMissingHandles();
    }

    CHECK(CON_HasCtrlHandler());
    Sys_InitSignalHandlers();
    if (expectedEvent == CTRL_BREAK_EVENT && RunningUnderWine()) {
        // Wine 8 rejects Break and later versions can terminate the child
        // without dispatching it. Keep the real handler on a separate thread.
        HANDLE worker = CreateThread(NULL, 0, DeliverBreak, NULL, 0, NULL);
        CHECK(worker && WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
        CloseHandle(worker);
    } else {
        CHECK(SetConsoleCtrlHandler(ObserveEvent, TRUE));
        if (!GenerateConsoleCtrlEvent(expectedEvent, 0)) {
            ExitProcess(CONTROL_EVENT_ERROR + GetLastError());
        }
    }
    for (;;) {
        CON_Input();
        Sleep(10);
    }
}

int main(int argc, char **argv)
{
    wchar_t executable[32768];
    wchar_t commandLine[64];
    STARTUPINFOW startup = {0};
    PROCESS_INFORMATION process;
    DWORD length;
    DWORD status = EXIT_FAILURE;
    DWORD flags = CREATE_NEW_CONSOLE;

    if (argc == 3 && strcmp(argv[1], "child") == 0) {
        RunChild(argv[2]);
    }
    if (argc != 2) {
        fprintf(stderr, "Usage: test_win32_console {console|redirected|missing|break}\n");
        return EXIT_FAILURE;
    }

    length = GetModuleFileNameW(NULL, executable, ARRAY_LEN(executable));
    CHECK(length > 0 && length < ARRAY_LEN(executable));
    CHECK(swprintf(commandLine, ARRAY_LEN(commandLine), L"test_win32_console child %hs", argv[1]) > 0);
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    if (RunningUnderWine()) {
        // Use Wine's headless console host. Its GUI host can block SetConsoleMode.
        flags = CREATE_NO_WINDOW;
        if (strcmp(argv[1], "break") == 0) {
            fprintf(stderr, "Wine: testing Ctrl+Break through the engine handler on a worker thread.\n");
        }
    }
    if (!CreateProcessW(executable, commandLine, NULL, NULL, FALSE, flags,
                        NULL, NULL, &startup, &process)) {
        fprintf(stderr, "%s: CreateProcess failed (%lu)\n", argv[1], GetLastError());
        return EXIT_FAILURE;
    }

    if (WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0) {
        if (!GetExitCodeProcess(process.hProcess, &status)) {
            fprintf(stderr, "%s: GetExitCodeProcess failed (%lu)\n", argv[1], GetLastError());
            status = EXIT_FAILURE;
        } else if (status >= CONTROL_EVENT_ERROR && status < 2 * CONTROL_EVENT_ERROR) {
            fprintf(stderr, "%s: GenerateConsoleCtrlEvent failed (%lu)\n", argv[1], status - CONTROL_EVENT_ERROR);
        } else if (status == EXIT_SUCCESS) {
            fprintf(stderr, "%s: child exited before verifying shutdown\n", argv[1]);
        } else if (status != SHUTDOWN_VERIFIED) {
            fprintf(stderr, "%s: child failed with code %lu (0x%08lx). "
                    "Small codes identify a line in test_win32_console.c.\n", argv[1], status, status);
        }
    } else {
        TerminateProcess(process.hProcess, EXIT_FAILURE);
        fprintf(stderr, "%s: the child did not finish console shutdown\n", argv[1]);
    }

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return status == SHUTDOWN_VERIFIED ? EXIT_SUCCESS : EXIT_FAILURE;
}
