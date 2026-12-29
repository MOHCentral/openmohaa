#include "cvar_archive.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* cmd.c truncates a command at 8191 bytes including its terminator. */
#define CVAR_ARCHIVE_LINE_SIZE 8192

static const char *const groupNames[] = {
    "Client", "Game", "Audio", "Renderer", "Server", "UI", "Other"
};

static int Cvar_ArchiveGroup(const char *name)
{
    if (strncmp(name, "cl_", 3) == 0) return 0;
    if (strncmp(name, "cg_", 3) == 0 || strncmp(name, "dm_", 3) == 0) return 1;
    if (strncmp(name, "s_", 2) == 0) return 2;
    if (strncmp(name, "r_", 2) == 0) return 3;
    if (strncmp(name, "sv_", 3) == 0) return 4;
    if (strncmp(name, "ui_", 3) == 0) return 5;
    return 6;
}

static unsigned char Cvar_ArchiveLower(unsigned char ch)
{
    return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
}

static int Cvar_ArchiveCompareNames(const char *left, const char *right)
{
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    while (*a && *b) {
        const int difference = (int)Cvar_ArchiveLower(*a) - (int)Cvar_ArchiveLower(*b);
        if (difference) return difference;
        ++a;
        ++b;
    }
    if (*a != *b) return (int)*a - (int)*b;
    return strcmp(left, right);
}

static int Cvar_ArchiveCompare(const void *left, const void *right)
{
    const cvarArchiveEntry_t *a = (const cvarArchiveEntry_t *)left;
    const cvarArchiveEntry_t *b = (const cvarArchiveEntry_t *)right;
    const int groupDifference = Cvar_ArchiveGroup(a->name) - Cvar_ArchiveGroup(b->name);
    return groupDifference ? groupDifference : Cvar_ArchiveCompareNames(a->name, b->name);
}

static int Cvar_ArchiveSafeName(const char *name)
{
    const unsigned char *p = (const unsigned char *)name;
    if (!*p) return 0;
    for (; *p; ++p) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')
            || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-' || *p == '.') {
            continue;
        }
        return 0;
    }
    return 1;
}

static int Cvar_ArchiveSafeValue(const char *value)
{
    const unsigned char *p = (const unsigned char *)value;
    for (; *p; ++p) {
        /* Quoted tokens preserve semicolons and backslashes, but cmd.c does
         * not parse backslash-escaped quotes or embedded line breaks. */
        if (*p == '"' || *p < 32 || *p == 127) return 0;
    }
    return 1;
}

static void Cvar_ArchiveWriteHex(char *destination, const char *source)
{
    static const char digits[] = "0123456789abcdef";
    const unsigned char *p = (const unsigned char *)source;
    if (!*p) {
        *destination++ = '-';
    } else {
        for (; *p; ++p) {
            *destination++ = digits[*p >> 4];
            *destination++ = digits[*p & 15];
        }
    }
    *destination = '\0';
}

static int Cvar_ArchiveFormatLine(char *line, size_t capacity, const char *name, const char *value)
{
    const size_t nameLength = strlen(name);
    const size_t valueLength = strlen(value);
    const int safeName = Cvar_ArchiveSafeName(name);
    if (safeName && Cvar_ArchiveSafeValue(value)) {
        if (nameLength + valueLength + sizeof("seta  \"\"\n") > capacity) return 0;
        return snprintf(line, capacity, "seta %s \"%s\"\n", name, value) > 0;
    }

    /* Hex tokens have no quotes, separators, comments, or whitespace. */
    if (nameLength > (capacity - 32) / 2 || valueLength > (capacity - 32) / 2
        || (safeName ? nameLength : 1 + 2 * nameLength)
            + (valueLength ? 2 * valueLength : 1) + 12 > capacity) return 0;
    strcpy(line, "setahex ");
    if (safeName) {
        strcat(line, name);
    } else {
        strcat(line, "@");
        Cvar_ArchiveWriteHex(line + strlen(line), name);
    }
    strcat(line, " ");
    Cvar_ArchiveWriteHex(line + strlen(line), value);
    strcat(line, "\n");
    return 1;
}

int Cvar_ArchiveWrite(
    const cvarArchiveEntry_t *entries, size_t count, cvarArchiveWrite_t writeLine, void *context)
{
    cvarArchiveEntry_t *sorted;
    size_t i;
    int lastGroup = -1;
    int skipped = 0;
    char line[CVAR_ARCHIVE_LINE_SIZE];

    if (!writeLine || (!entries && count) || count > SIZE_MAX / sizeof(*sorted)) return -1;
    if (!count) return 0;
    sorted = (cvarArchiveEntry_t *)malloc(count * sizeof(*sorted));
    if (!sorted) return -1;
    memcpy(sorted, entries, count * sizeof(*sorted));
    qsort(sorted, count, sizeof(*sorted), Cvar_ArchiveCompare);

    for (i = 0; i < count; ++i) {
        const int group = Cvar_ArchiveGroup(sorted[i].name);
        if (group != lastGroup) {
            snprintf(line, sizeof(line), "// %s\n", groupNames[group]);
            writeLine(context, line, strlen(line));
            lastGroup = group;
        }
        if (Cvar_ArchiveFormatLine(line, sizeof(line), sorted[i].name, sorted[i].value)) {
            writeLine(context, line, strlen(line));
        } else {
            ++skipped;
        }
    }
    free(sorted);
    return skipped;
}

static int Cvar_ArchiveHexDigit(unsigned char digit)
{
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}

int Cvar_ArchiveDecodeHex(const char *encoded, char *output, size_t capacity)
{
    size_t i, length;
    if (!encoded || !output || !capacity) return 0;
    if (strcmp(encoded, "-") == 0) {
        output[0] = '\0';
        return 1;
    }
    length = strlen(encoded);
    if (!length || (length & 1) || length / 2 >= capacity) return 0;
    for (i = 0; i < length; i += 2) {
        const int high = Cvar_ArchiveHexDigit((unsigned char)encoded[i]);
        const int low = Cvar_ArchiveHexDigit((unsigned char)encoded[i + 1]);
        if (high < 0 || low < 0 || (high == 0 && low == 0)) return 0;
        output[i / 2] = (char)((high << 4) | low);
    }
    output[length / 2] = '\0';
    return 1;
}

int Cvar_ArchiveDecodeName(const char *encoded, char *output, size_t capacity)
{
    size_t length;
    if (!encoded || !output || !capacity) return 0;
    if (encoded[0] == '@') {
        return Cvar_ArchiveDecodeHex(encoded + 1, output, capacity) && output[0] != '\0';
    }
    if (!Cvar_ArchiveSafeName(encoded)) return 0;
    length = strlen(encoded);
    if (length >= capacity) return 0;
    memcpy(output, encoded, length + 1);
    return 1;
}
