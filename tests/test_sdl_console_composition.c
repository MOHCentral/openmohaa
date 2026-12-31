#include <stdio.h>
#include <stdlib.h>

#include "../code/sdl/sdl_console_composition.h"

#define CHECK(condition) do { \
	if( !(condition) ) { \
		fprintf( stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition ); \
		exit( 1 ); \
	} \
} while( 0 )

typedef struct {
	inConsoleComposition_t composition;
	int toggles;
	int characters[16];
	int characterCount;
} testInput_t;

static void textEvent( testInput_t *input, const int *text, int count )
{
	int i;
	for( i = 0; i < count; i++ ) {
		int consoleCharacter = text[i] == '~' || text[i] == '`';
		inConsoleTextAction_t action = IN_ConsoleCompositionTextAction(
			&input->composition, consoleCharacter, i == 0 );
		if( action == IN_CONSOLE_TEXT_TOGGLE )
			input->toggles++;
		else if( action == IN_CONSOLE_TEXT_CHARACTER )
			input->characters[input->characterCount++] = text[i];
	}
}

static void reset( testInput_t *input )
{
	IN_ConsoleCompositionReset( &input->composition );
	input->toggles = 0;
	input->characterCount = 0;
}

int main( void )
{
	testInput_t input = { 0 };
	const int tilde[] = { '~' };
	const int grave[] = { '`' };
	const int delayedNoncomposable[] = { '~', 'x' };
	const int immediateWithText[] = { '~', 0x1f642 };
	const int composed[] = { 0xe3 };
	const int ordinary[] = { 'a' };
	const int nonTextKeys[] = { '\t', '\r', 0x1b, '\b', 0x7f, 0x4000003a };
	size_t i;

	// An ordinary console key and its immediate text toggle only once.
	IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, '`' );
	input.toggles++;
	textEvent( &input, tilde, 1 );
	IN_ConsoleCompositionKeyUp( &input.composition );
	CHECK( input.toggles == 1 && input.characterCount == 0 );
	textEvent( &input, grave, 1 );
	CHECK( input.toggles == 2 && input.characterCount == 0 );

	// Dead-key text can arrive after console keyup, with the next key's
	// text. The delayed tilde is consumed and the next character survives.
	reset( &input );
	IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, 0 );
	input.toggles++;
	IN_ConsoleCompositionKeyUp( &input.composition );
	IN_ConsoleCompositionKeyDown( &input.composition, K_SHIFT, 0 );
	IN_ConsoleCompositionKeyUp( &input.composition );
	IN_ConsoleCompositionKeyDown( &input.composition, 'x', 'x' );
	textEvent( &input, delayedNoncomposable, 2 );
	IN_ConsoleCompositionKeyUp( &input.composition );
	CHECK( input.toggles == 1 && input.characterCount == 1 && input.characters[0] == 'x' );

	// A composed Unicode character remains text; a later independently
	// entered console character still toggles.
	reset( &input );
	IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, '`' );
	input.toggles++;
	IN_ConsoleCompositionKeyUp( &input.composition );
	IN_ConsoleCompositionKeyDown( &input.composition, 'a', 'a' );
	textEvent( &input, composed, 1 );
	IN_ConsoleCompositionKeyUp( &input.composition );
	textEvent( &input, tilde, 1 );
	CHECK( input.toggles == 2 && input.characterCount == 1 && input.characters[0] == 0xe3 );

	// Only the console key's first immediate character is consumed.
	reset( &input );
	IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, '`' );
	input.toggles++;
	textEvent( &input, immediateWithText, 2 );
	CHECK( input.toggles == 1 && input.characterCount == 1 && input.characters[0] == 0x1f642 );
	IN_ConsoleCompositionKeyUp( &input.composition );

	// A non-text navigation key cannot leave stale suppression behind.
	reset( &input );
	IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, '`' );
	input.toggles++;
	IN_ConsoleCompositionKeyUp( &input.composition );
	IN_ConsoleCompositionKeyDown( &input.composition, K_LEFTARROW, 0 );
	IN_ConsoleCompositionKeyUp( &input.composition );
	IN_ConsoleCompositionKeyDown( &input.composition, 'a', 'a' );
	textEvent( &input, ordinary, 1 );
	IN_ConsoleCompositionKeyUp( &input.composition );
	textEvent( &input, tilde, 1 );
	CHECK( input.toggles == 2 && input.characterCount == 1 && input.characters[0] == 'a' );

	// Control keys and SDL's encoded scancodes (e.g. F1) cannot produce
	// a delayed '~'. Shift+grave must still toggle independently.
	for( i = 0; i < sizeof( nonTextKeys ) / sizeof( nonTextKeys[0] ); i++ ) {
		reset( &input );
		IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, nonTextKeys[i] );
		input.toggles++;
		IN_ConsoleCompositionKeyUp( &input.composition );
		IN_ConsoleCompositionKeyDown( &input.composition, K_SHIFT, 0 );
		IN_ConsoleCompositionKeyDown( &input.composition, '`', '`' );
		textEvent( &input, tilde, 1 );
		CHECK( input.toggles == 2 && input.characterCount == 0 );
	}

	// Focus loss cancels a pending dead-key character.
	reset( &input );
	IN_ConsoleCompositionKeyDown( &input.composition, K_CONSOLE, '`' );
	input.toggles++;
	IN_ConsoleCompositionReset( &input.composition );
	textEvent( &input, tilde, 1 );
	CHECK( input.toggles == 2 );

	return 0;
}
