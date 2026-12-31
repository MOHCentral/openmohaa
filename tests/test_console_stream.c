#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "sys/con_stream.h"

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static const char *input;
static int available;

static int ReadChunk(char *buffer, int size)
{
    if (!input)
        return 0;
    if (!available)
        return -1;
    if (size > available)
        size = available;
    memcpy(buffer, input, size);
    input += size;
    available -= size;
    return size;
}

int main(void)
{
    static const char tail[] = "tus\r\n\nnext\0end";
    char commands[2 * MAX_EDIT_LINE + 16];
    conStream_t stream = {0};
    char *line;

    input = "sta";
    available = 3;
    CHECK(!CON_StreamInput(&stream, ReadChunk));
    CHECK(!CON_StreamInput(&stream, ReadChunk));
    input = tail;
    available = sizeof(tail) - 1;
    line = CON_StreamInput(&stream, ReadChunk);
    CHECK(line && !strcmp(line, "status"));
    line = CON_StreamInput(&stream, ReadChunk);
    CHECK(line && !strcmp(line, "next"));
    CHECK(!CON_StreamInput(&stream, ReadChunk));
    input = NULL;
    line = CON_StreamInput(&stream, ReadChunk);
    CHECK(line && !strcmp(line, "end"));
    CHECK(!CON_StreamInput(&stream, ReadChunk));

    // The longest valid CRLF line spans two reads. Ignore the next
    // oversized command, including its suffix, and recover at the newline.
    memset(&stream, 0, sizeof(stream));
    memset(commands, 'x', sizeof(commands));
    commands[MAX_EDIT_LINE - 1] = '\r';
    commands[MAX_EDIT_LINE] = '\n';
    memcpy(commands + 2 * MAX_EDIT_LINE + 1, "tail\nhelp\n", 10);
    input = commands;
    available = 2 * MAX_EDIT_LINE + 11;
    CHECK(!CON_StreamInput(&stream, ReadChunk));
    line = CON_StreamInput(&stream, ReadChunk);
    CHECK(line && strlen(line) == MAX_EDIT_LINE - 1 && !strchr(line, '\r'));
    line = CON_StreamInput(&stream, ReadChunk);
    CHECK(line && !strcmp(line, "help"));
    input = NULL;
    CHECK(!CON_StreamInput(&stream, ReadChunk));
    return 0;
}
