/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"
#include "con_stream.h"
#include "../qcommon/admin_credentials.h"
#include "windows.h"
#include <stdio.h>

#define QCONSOLE_HISTORY 32

static WORD qconsole_attrib;
static WORD qconsole_backgroundAttrib;

// saved console status
static DWORD qconsole_orig_mode;
static CONSOLE_CURSOR_INFO qconsole_orig_cursorinfo;

// cmd history
static char qconsole_history[ QCONSOLE_HISTORY ][ MAX_EDIT_LINE ];
static int qconsole_history_pos = -1;
static int qconsole_history_lines = 0;
static int qconsole_history_oldest = 0;

// current edit buffer
static char qconsole_line[ MAX_EDIT_LINE ];
static int qconsole_linelen = 0;
static qboolean qconsole_drawinput = qtrue;
static int qconsole_cursor;

static HANDLE qconsole_hout = INVALID_HANDLE_VALUE;
static HANDLE qconsole_hin = INVALID_HANDLE_VALUE;
static qboolean qconsole_hin_valid = qfalse;
static qboolean qconsole_hout_valid = qfalse;
static qboolean qconsole_orig_cursorinfo_valid = qfalse;
static qboolean qconsole_attrib_valid = qfalse;
static DWORD qconsole_stdin_type;
static conStream_t qconsole_stream;
static qboolean qconsole_ctrl_handler_installed = qfalse;

enum { CON_RUNNING, CON_QUIT_PENDING, CON_QUITTING };
static volatile LONG qconsole_shutdown_state = CON_RUNNING;

qboolean CON_HasCtrlHandler( void )
{
	return qconsole_ctrl_handler_installed;
}

static qboolean CON_IsValidHandle( HANDLE handle )
{
	return handle != NULL && handle != INVALID_HANDLE_VALUE;
}

/*
==================
CON_ColorCharToAttrib

Convert Quake color character to Windows text attrib
==================
*/
static WORD CON_ColorCharToAttrib( char color ) {
	WORD attrib;

	if ( color == COLOR_WHITE )
	{
		// use console's foreground and background colors
		attrib = qconsole_attrib;
	}
	else
	{
		float *rgba = g_color_table[ ColorIndex( color ) ];

		// set foreground color
		attrib = ( rgba[0] >= 0.5 ? FOREGROUND_RED		: 0 ) |
				( rgba[1] >= 0.5 ? FOREGROUND_GREEN		: 0 ) |
				( rgba[2] >= 0.5 ? FOREGROUND_BLUE		: 0 ) |
				( rgba[3] >= 0.5 ? FOREGROUND_INTENSITY	: 0 );

		// use console's background color
		attrib |= qconsole_backgroundAttrib;
	}

	return attrib;
}

/*
==================
CON_CtrlHandler

Windows invokes the console control handler on a separate thread and uses
CTRL_* event codes that do not match CRT signal numbers (for example,
CTRL_C_EVENT is 0 and CTRL_CLOSE_EVENT collides with SIGINT at 2). Signal the
main thread to shut down gracefully instead of calling Sys_SigHandler() from
the handler thread.
==================
*/
static BOOL WINAPI CON_CtrlHandler( DWORD sig )
{
	LONG alreadyRequested;

	switch( sig )
	{
		case CTRL_C_EVENT:
		case CTRL_BREAK_EVENT:
		case CTRL_CLOSE_EVENT:
		case CTRL_LOGOFF_EVENT:
		case CTRL_SHUTDOWN_EVENT:
			break;
		default:
			return FALSE;
	}

	alreadyRequested = InterlockedCompareExchange( &qconsole_shutdown_state, CON_QUIT_PENDING, CON_RUNNING );
	// Allow a second Ctrl-C/Ctrl-Break to force-terminate a hung process.
	if( sig == CTRL_C_EVENT || sig == CTRL_BREAK_EVENT )
		return alreadyRequested == CON_RUNNING;

	// Windows terminates the process when this handler returns for these events.
	// Give Sys_Exit time to finish all cleanup and exit the process itself.
	Sleep( 5000 );

	return TRUE;
}

/*
==================
CON_HistAdd
==================
*/
static void CON_HistAdd( void )
{
	Q_strncpyz( qconsole_history[ qconsole_history_oldest ], qconsole_line,
		sizeof( qconsole_history[ qconsole_history_oldest ] ) );

	if( qconsole_history_lines < QCONSOLE_HISTORY )
		qconsole_history_lines++;

	if( qconsole_history_oldest >= QCONSOLE_HISTORY - 1 )
		qconsole_history_oldest = 0;
	else
		qconsole_history_oldest++;

	qconsole_history_pos = qconsole_history_oldest;
}

/*
==================
CON_HistPrev
==================
*/
static void CON_HistPrev( void )
{
	int pos;

	pos = ( qconsole_history_pos < 1 ) ?
		( QCONSOLE_HISTORY - 1 ) : ( qconsole_history_pos - 1 );

	// don' t allow looping through history
	if( pos == qconsole_history_oldest || pos >= qconsole_history_lines )
		return;

	qconsole_history_pos = pos;
	Q_strncpyz( qconsole_line, qconsole_history[ qconsole_history_pos ], 
		sizeof( qconsole_line ) );
	qconsole_linelen = strlen( qconsole_line );
	qconsole_cursor = qconsole_linelen;
}

/*
==================
CON_HistNext
==================
*/
static void CON_HistNext( void )
{
	int pos;

	// don' t allow looping through history
	if( qconsole_history_pos == qconsole_history_oldest )
		return;

	pos = ( qconsole_history_pos >= QCONSOLE_HISTORY - 1 ) ?
		0 : ( qconsole_history_pos + 1 ); 

	// clear the edit buffer if they try to advance to a future command
	if( pos == qconsole_history_oldest )
	{
		qconsole_history_pos = pos;
		qconsole_line[ 0 ] = '\0';
		qconsole_linelen = 0;
		qconsole_cursor = qconsole_linelen;
		return;
	}

	qconsole_history_pos = pos;
	Q_strncpyz( qconsole_line, qconsole_history[ qconsole_history_pos ],
		sizeof( qconsole_line ) );
	qconsole_linelen = strlen( qconsole_line );
	qconsole_cursor = qconsole_linelen;
}


/*
==================
CON_Show
==================
*/
static void CON_Show( void )
{
	CONSOLE_SCREEN_BUFFER_INFO binfo;
	COORD writeSize = { MAX_EDIT_LINE, 1 };
	COORD writePos = { 0, 0 };
	SMALL_RECT writeArea = { 0, 0, 0, 0 };
	COORD cursorPos;
	int i;
	int windowRight;
	CHAR_INFO line[ MAX_EDIT_LINE ];
	WORD attrib;

	if( !qconsole_hout_valid )
		return;

	if( !GetConsoleScreenBufferInfo( qconsole_hout, &binfo ) )
		return;

	// if we're in the middle of printf, don't bother writing the buffer
	if( !qconsole_drawinput )
		return;

	windowRight = binfo.srWindow.Right;
	if( windowRight <= 0 )
		return;

	writeArea.Left = 0;
	writeArea.Top = binfo.dwCursorPosition.Y; 
	writeArea.Bottom = binfo.dwCursorPosition.Y; 
	writeArea.Right = MAX_EDIT_LINE - 1;

	// set color to white
	attrib = CON_ColorCharToAttrib( COLOR_WHITE );

	// build a space-padded CHAR_INFO array
	for( i = 0; i < MAX_EDIT_LINE; i++ )
	{
		if( i < qconsole_linelen )
		{
			if( i + 1 < qconsole_linelen && Q_IsColorString( qconsole_line + i ) )
				attrib = CON_ColorCharToAttrib( *( qconsole_line + i + 1 ) );

			line[ i ].Char.AsciiChar = qconsole_line[ i ];
		}
		else
			line[ i ].Char.AsciiChar = ' ';

		line[ i ].Attributes = attrib;
	}

	if( qconsole_linelen > windowRight )
	{
		int offset = qconsole_linelen - windowRight;
		if( offset > MAX_EDIT_LINE - 1 )
			offset = MAX_EDIT_LINE - 1;

		writeSize.X = (SHORT)( MAX_EDIT_LINE - offset );
		writeArea.Right = writeSize.X - 1;
		WriteConsoleOutput( qconsole_hout, line + offset,
			writeSize, writePos, &writeArea );
	}
	else
	{
		WriteConsoleOutput( qconsole_hout, line, writeSize,
			writePos, &writeArea );
	}

	// set cursor position
	cursorPos.Y = binfo.dwCursorPosition.Y;
	cursorPos.X = qconsole_cursor < qconsole_linelen
					? qconsole_cursor
					: qconsole_linelen > windowRight
						? windowRight
						: qconsole_linelen;

	SetConsoleCursorPosition( qconsole_hout, cursorPos );
}

/*
==================
CON_Hide
==================
*/
static void CON_Hide( void )
{
	int realLen;

	realLen = qconsole_linelen;

	// remove input line from console output buffer
	qconsole_linelen = 0;
	CON_Show( );

	qconsole_linelen = realLen;
}


/*
==================
CON_Shutdown
==================
*/
void CON_Shutdown( void )
{
	qconsole_stdin_type = FILE_TYPE_UNKNOWN;
	memset( &qconsole_stream, 0, sizeof( qconsole_stream ) );

	if( qconsole_ctrl_handler_installed )
	{
		SetConsoleCtrlHandler( CON_CtrlHandler, FALSE );
		qconsole_ctrl_handler_installed = qfalse;
	}

	if( qconsole_hout_valid )
		CON_Hide( );

	if( qconsole_hin_valid )
	{
		SetConsoleMode( qconsole_hin, qconsole_orig_mode );
		qconsole_hin_valid = qfalse;
	}

	if( qconsole_hout_valid )
	{
		if( qconsole_orig_cursorinfo_valid )
		{
			SetConsoleCursorInfo( qconsole_hout, &qconsole_orig_cursorinfo );
			qconsole_orig_cursorinfo_valid = qfalse;
		}
		if( qconsole_attrib_valid )
		{
			SetConsoleTextAttribute( qconsole_hout, qconsole_attrib );
			qconsole_attrib_valid = qfalse;
		}
		qconsole_hout_valid = qfalse;
	}
}

/*
==================
CON_Init
==================
*/
void CON_Init( void )
{
	CONSOLE_SCREEN_BUFFER_INFO info;
	int i;

	InterlockedExchange( &qconsole_shutdown_state, CON_RUNNING );

	qconsole_hin_valid = qfalse;
	qconsole_hout_valid = qfalse;
	qconsole_orig_cursorinfo_valid = qfalse;
	qconsole_attrib_valid = qfalse;

	qconsole_stdin_type = FILE_TYPE_UNKNOWN;
	memset( &qconsole_stream, 0, sizeof( qconsole_stream ) );

	// initialize history
	for( i = 0; i < QCONSOLE_HISTORY; i++ )
		qconsole_history[ i ][ 0 ] = '\0';

	// handle Ctrl-C or other console termination
	qconsole_ctrl_handler_installed =
		SetConsoleCtrlHandler( CON_CtrlHandler, TRUE ) != FALSE;

	qconsole_hin = GetStdHandle( STD_INPUT_HANDLE );
	if( CON_IsValidHandle( qconsole_hin ) &&
		GetConsoleMode( qconsole_hin, &qconsole_orig_mode ) )
	{
		qconsole_hin_valid = qtrue;

		// allow mouse wheel scrolling
		SetConsoleMode( qconsole_hin,
			qconsole_orig_mode & ~ENABLE_MOUSE_INPUT );

		FlushConsoleInputBuffer( qconsole_hin );
	}
	else if( CON_IsValidHandle( qconsole_hin ) )
	{
		qconsole_stdin_type = GetFileType( qconsole_hin );
	}

	qconsole_hout = GetStdHandle( STD_OUTPUT_HANDLE );
	if( CON_IsValidHandle( qconsole_hout ) &&
		GetConsoleScreenBufferInfo( qconsole_hout, &info ) )
	{
		qconsole_hout_valid = qtrue;
		qconsole_attrib = info.wAttributes;
		qconsole_backgroundAttrib = qconsole_attrib & (BACKGROUND_BLUE|BACKGROUND_GREEN|BACKGROUND_RED|BACKGROUND_INTENSITY);
		qconsole_attrib_valid = qtrue;

		qconsole_orig_cursorinfo_valid =
			GetConsoleCursorInfo( qconsole_hout, &qconsole_orig_cursorinfo ) != FALSE;

		SetConsoleTitle(CLIENT_WINDOW_TITLE " Dedicated Server Console");

		// set text color to white
		SetConsoleTextAttribute( qconsole_hout, CON_ColorCharToAttrib( COLOR_WHITE ) );
	}
}

static int CON_ReadStdin( char *buffer, int size )
{
	DWORD count = 0;

	if( qconsole_stdin_type == FILE_TYPE_PIPE )
	{
		DWORD available;
		if( !PeekNamedPipe( qconsole_hin, NULL, 0, NULL, &available, NULL ) )
			return GetLastError() == ERROR_BROKEN_PIPE ? 0 : -1;
		if( !available )
			return -1;
		if( available < (DWORD)size )
			size = (int)available;
	}
	else if( qconsole_stdin_type != FILE_TYPE_DISK )
		return 0;

	if( !ReadFile( qconsole_hin, buffer, size, &count, NULL ) )
		return GetLastError() == ERROR_BROKEN_PIPE ? 0 : -1;
	return (int)count;
}

/*
==================
CON_Input
==================
*/
char *CON_Input( void )
{
	INPUT_RECORD buff[ MAX_EDIT_LINE ];
	DWORD count = 0, events = 0;
	WORD key = 0;
	int i;
	int newlinepos = -1;

	// Final packet profiling can poll console input again inside Com_Quit_f.
	switch( InterlockedCompareExchange( &qconsole_shutdown_state, CON_QUITTING, CON_QUIT_PENDING ) )
	{
		case CON_QUIT_PENDING:
			Cmd_TokenizeString( "" );
			Com_Quit_f();
			return NULL;
		case CON_QUITTING:
			return NULL;
	}

	if( !qconsole_hin_valid )
		return CON_StreamInput( &qconsole_stream, CON_ReadStdin );

	if( !GetNumberOfConsoleInputEvents( qconsole_hin, &events ) )
		return NULL;

	if( events < 1 )
		return NULL;
  
	// if we have overflowed, start dropping oldest input events
	if( events >= MAX_EDIT_LINE )
	{
		ReadConsoleInput( qconsole_hin, buff, 1, &events );
		return NULL;
	} 

	if( !ReadConsoleInput( qconsole_hin, buff, events, &count ) )
		return NULL;

	FlushConsoleInputBuffer( qconsole_hin );

	for( i = 0; i < count; i++ )
	{
		if( buff[ i ].EventType != KEY_EVENT )
			continue;
		if( !buff[ i ].Event.KeyEvent.bKeyDown ) 
			continue;

		key = buff[ i ].Event.KeyEvent.wVirtualKeyCode;

		if( key == VK_RETURN )
		{
			newlinepos = i;
			qconsole_cursor = 0;
			break;
		}
		else if( key == VK_UP )
		{
			CON_HistPrev();
			break;
		}
		else if( key == VK_DOWN )
		{
			CON_HistNext();
			break;
		}
		else if( key == VK_LEFT )
		{
			qconsole_cursor--;
			if ( qconsole_cursor < 0 )
			{
				qconsole_cursor = 0;
			}
			break;
		}
		else if( key == VK_RIGHT )
		{
			qconsole_cursor++;
			if ( qconsole_cursor > qconsole_linelen )
			{
				qconsole_cursor = qconsole_linelen;
			}
			break;
		}
		else if( key == VK_HOME )
		{
			qconsole_cursor = 0;
			break;
		}
		else if( key == VK_END )
		{
			qconsole_cursor = qconsole_linelen;
			break;
		}
		else if( key == VK_TAB )
		{
			field_t f;

			Q_strncpyz( f.buffer, qconsole_line,
				sizeof( f.buffer ) );
			Field_AutoComplete( &f );
			Q_strncpyz( qconsole_line, f.buffer,
				sizeof( qconsole_line ) );
			qconsole_linelen = strlen( qconsole_line );
			qconsole_cursor = qconsole_linelen;
			break;
		}

		if( qconsole_linelen < sizeof( qconsole_line ) - 1 )
		{
			char c = buff[ i ].Event.KeyEvent.uChar.AsciiChar;

			if( key == VK_BACK )
			{
				if ( qconsole_cursor > 0 )
				{
					int newlen = ( qconsole_linelen > 0 ) ? qconsole_linelen - 1 : 0;
					if ( qconsole_cursor < qconsole_linelen )
					{
						memmove( qconsole_line + qconsole_cursor - 1,
									qconsole_line + qconsole_cursor,
									qconsole_linelen - qconsole_cursor );
					}

					qconsole_line[ newlen ] = '\0';
					qconsole_linelen = newlen;
					qconsole_cursor--;
				}
			}
			else if( c )
			{
				if ( qconsole_linelen > qconsole_cursor )
				{
					memmove( qconsole_line + qconsole_cursor + 1,
								qconsole_line + qconsole_cursor,
								qconsole_linelen - qconsole_cursor );
				}

				qconsole_line[ qconsole_cursor++ ] = c;

				qconsole_linelen++;
				qconsole_line[ qconsole_linelen ] = '\0'; 
			}
		}
	}

	if( newlinepos < 0) {
		CON_Show();
		return NULL;
	}

	if( !qconsole_linelen )
	{
		CON_Show();
		Com_Printf( "\n" );
		return NULL;
	}

	qconsole_linelen = 0;
	CON_Show();

	if (!Com_HasAdminCredentials(qconsole_line)) {
		CON_HistAdd();
		Com_Printf( "%s\n", qconsole_line );
	}

	return qconsole_line;
}

/*
=================
CON_WindowsColorPrint

Set text colors based on Q3 color codes
=================
*/
void CON_WindowsColorPrint( const char *msg )
{
	static char buffer[ MAXPRINTMSG ];
	int         length = 0;

	while( *msg )
	{
		qconsole_drawinput = ( *msg == '\n' );

		if( Q_IsColorString( msg ) || *msg == '\n' )
		{
			// First empty the buffer
			if( length > 0 )
			{
				buffer[ length ] = '\0';
				fputs( buffer, stderr );
				length = 0;
			}

			if( *msg == '\n' )
			{
				// Reset color and then add the newline
				if( qconsole_hout_valid && qconsole_attrib_valid )
					SetConsoleTextAttribute( qconsole_hout, CON_ColorCharToAttrib( COLOR_WHITE ) );
				fputs( "\n", stderr );
				msg++;
			}
			else
			{
				// Set the color
				if( qconsole_hout_valid && qconsole_attrib_valid )
					SetConsoleTextAttribute( qconsole_hout, CON_ColorCharToAttrib( *( msg + 1 ) ) );
				msg += 2;
			}
		}
		else
		{
			if( length >= MAXPRINTMSG - 1 )
				break;

			buffer[ length ] = *msg;
			length++;
			msg++;
		}
	}

	// Empty anything still left in the buffer
	if( length > 0 )
	{
		buffer[ length ] = '\0';
		fputs( buffer, stderr );
	}

	if( !qconsole_hout_valid )
		fflush( stderr );
}

/*
==================
CON_Print
==================
*/
void CON_Print( const char *msg )
{
	CON_Hide( );

	CON_WindowsColorPrint( msg );

	CON_Show( );
}
