#ifndef SDL_CONSOLE_COMPOSITION_H
#define SDL_CONSOLE_COMPOSITION_H

#include "../client/keycodes.h"

typedef struct {
	keyNum_t lastKeyDown;
	int pendingConsoleCharacter;
	int interveningKeyDowns;
} inConsoleComposition_t;

typedef enum {
	IN_CONSOLE_TEXT_CHARACTER,
	IN_CONSOLE_TEXT_TOGGLE,
	IN_CONSOLE_TEXT_SUPPRESS
} inConsoleTextAction_t;

static inline void IN_ConsoleCompositionReset( inConsoleComposition_t *state )
{
	state->lastKeyDown = (keyNum_t)0;
	state->pendingConsoleCharacter = 0;
	state->interveningKeyDowns = 0;
}

static inline void IN_ConsoleCompositionKeyDown( inConsoleComposition_t *state, keyNum_t key, int symbol )
{
	state->lastKeyDown = key;
	if( key == K_CONSOLE ) {
		// A dead key may have an unknown symbol (0). Exclude control
		// characters and SDL scancodes, which are outside Unicode.
		state->pendingConsoleCharacter = symbol == 0 ||
			( symbol >= ' ' && symbol != 0x7f && symbol <= 0x10ffff );
		state->interveningKeyDowns = 0;
	} else if( state->pendingConsoleCharacter && key != K_SHIFT && key != K_CTRL &&
		key != K_ALT && key != K_MODE && key != K_COMMAND && key != K_SUPER ) {
		// A dead key's text may arrive with the next printable key. If that
		// key produces no text, don't suppress a later console character.
		if( state->interveningKeyDowns++ )
			state->pendingConsoleCharacter = 0;
	}
}

static inline void IN_ConsoleCompositionKeyUp( inConsoleComposition_t *state )
{
	state->lastKeyDown = (keyNum_t)0;
}

static inline inConsoleTextAction_t IN_ConsoleCompositionTextAction(
	inConsoleComposition_t *state, int isConsoleCharacter, int firstCharacter )
{
	// An ordinary console key can generate text immediately. Consume only
	// its own character, leaving any subsequent characters in the event.
	if( firstCharacter && state->lastKeyDown == K_CONSOLE ) {
		state->pendingConsoleCharacter = 0;
		return IN_CONSOLE_TEXT_SUPPRESS;
	}

	if( firstCharacter && state->pendingConsoleCharacter ) {
		state->pendingConsoleCharacter = 0;
		if( isConsoleCharacter )
			return IN_CONSOLE_TEXT_SUPPRESS;
	}

	return isConsoleCharacter ? IN_CONSOLE_TEXT_TOGGLE : IN_CONSOLE_TEXT_CHARACTER;
}

#endif
