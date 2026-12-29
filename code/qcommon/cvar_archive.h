#ifndef CVAR_ARCHIVE_H
#define CVAR_ARCHIVE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    const char *value;
} cvarArchiveEntry_t;

typedef void (*cvarArchiveWrite_t)(void *context, const char *text, size_t length);

/* Writes named groups in a stable order. Returns the number of entries that
 * could not fit within the command parser's line limit. */
int Cvar_ArchiveWrite(
    const cvarArchiveEntry_t *entries, size_t count, cvarArchiveWrite_t writeLine, void *context);

/* In setahex, ordinary names stay readable; names prefixed with '@' are hex.
 * A single '-' encodes an empty value. Rejects malformed hex and NUL bytes. */
int Cvar_ArchiveDecodeName(const char *encoded, char *output, size_t capacity);
int Cvar_ArchiveDecodeHex(const char *encoded, char *output, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif
