#pragma once

#include <signal.h>
#include "sys_local.h"

static inline void Sys_InitSignalHandlers( void )
{
	signal( SIGILL, Sys_SigHandler );
	signal( SIGFPE, Sys_SigHandler );
	signal( SIGSEGV, Sys_SigHandler );
	signal( SIGTERM, Sys_SigHandler );
#ifdef _WIN32
	// A later CRT Ctrl+C handler can run before the console handler, or
	// re-enter engine shutdown on the control thread during teardown.
	if( CON_HasCtrlHandler() )
		return;
#endif
	signal( SIGINT, Sys_SigHandler );
}
