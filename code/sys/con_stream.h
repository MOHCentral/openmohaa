#pragma once

// A read from redirected stdin may contain part of a command or several.
// Keep the unread bytes separate from the line returned to the event loop.
typedef struct {
	char chunk[MAX_EDIT_LINE];
	int next, count;
	char line[MAX_EDIT_LINE + 1]; // allow a trailing CR at the length limit
	int length;
	qboolean eof;
} conStream_t;

// readInput returns a byte count, zero at EOF or -1 if nothing is ready.
// Read at most once per poll so a busy pipe cannot stall the server.
static inline char *CON_StreamInput( conStream_t *stream, int (*readInput)(char *, int) )
{
	qboolean polled = qfalse;

	while( !stream->eof )
	{
		char c;

		if( stream->next == stream->count )
		{
			int count;
			if( polled )
				return NULL;
			polled = qtrue;
			count = readInput( stream->chunk, sizeof( stream->chunk ) );
			if( count < 0 )
				return NULL;

			stream->next = 0;
			stream->count = count;
			stream->eof = count == 0;
		}

		c = stream->eof ? '\n' : stream->chunk[stream->next++];
		if( c == '\n' || c == '\0' )
		{
			int len = stream->length;
			stream->length = 0;
			if( len && stream->line[len - 1] == '\r' )
				len--;
			if( len > 0 && len < MAX_EDIT_LINE )
			{
				stream->line[len] = '\0';
				return stream->line;
			}
		}
		else if( stream->length < (int)sizeof( stream->line ) )
		{
			// Saturate on overflow and discard the entire oversized line.
			stream->line[stream->length++] = c;
		}
	}
	return NULL;
}
