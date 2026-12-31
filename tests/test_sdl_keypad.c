#include <stdio.h>
#include <stdlib.h>

#define SDL_MAIN_HANDLED
#include "../code/sdl/sdl_keypad.h"

#define CHECK(condition) do { \
	if( !(condition) ) { \
		fprintf( stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition ); \
		exit( 1 ); \
	} \
} while( 0 )

typedef struct {
	int held[MAX_KEYS];
	int movementSources;
} inputState_t;

static keyNum_t keyFor( SDL_Scancode scancode, SDL_Keycode symbol, SDL_Keymod modifiers )
{
	SDL_Keysym keysym = { 0 };
	keysym.scancode = scancode;
	keysym.sym = symbol;
	keysym.mod = modifiers;
	return IN_PhysicalNavigationKey( keysym.scancode );
}

static void movementEvent( inputState_t *state, SDL_Scancode scancode,
	SDL_Keycode symbol, SDL_Keymod modifiers, int down )
{
	keyNum_t key = keyFor( scancode, symbol, modifiers );
	CHECK( key > 0 && key < MAX_KEYS );
	if( down && !state->held[key] ) {
		state->held[key] = 1;
		state->movementSources++;
	} else if( !down && state->held[key] ) {
		state->held[key] = 0;
		state->movementSources--;
	}
}

int main( void )
{
	static const keyNum_t keypad[10] = {
		K_KP_INS, K_KP_END, K_KP_DOWNARROW, K_KP_PGDN,
		K_KP_LEFTARROW, K_KP_5, K_KP_RIGHTARROW,
		K_KP_HOME, K_KP_UPARROW, K_KP_PGUP
	};
	static const SDL_Scancode keypadScancodes[10] = {
		SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2,
		SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5,
		SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8,
		SDL_SCANCODE_KP_9
	};
	static const SDL_Scancode arrows[4] = {
		SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN
	};
	static const keyNum_t arrowKeys[4] = {
		K_LEFTARROW, K_RIGHTARROW, K_UPARROW, K_DOWNARROW
	};
	inputState_t state = { { 0 }, 0 };
	int i;

	for( i = 0; i < 10; i++ ) {
		CHECK( keyFor( keypadScancodes[i], SDLK_DOWN, KMOD_NONE ) == keypad[i] );
		CHECK( keyFor( keypadScancodes[i], SDLK_0 + i, KMOD_NUM ) == keypad[i] );
	}
	for( i = 0; i < 4; i++ )
		CHECK( keyFor( arrows[i], SDLK_KP_2, KMOD_NUM ) == arrowKeys[i] );

	CHECK( keyFor( SDL_SCANCODE_KP_PERIOD, SDLK_DELETE, KMOD_NONE ) == K_KP_DEL );
	CHECK( keyFor( SDL_SCANCODE_KP_ENTER, SDLK_RETURN, KMOD_NONE ) == K_KP_ENTER );
	CHECK( keyFor( SDL_SCANCODE_KP_PLUS, SDLK_PLUS, KMOD_NONE ) == K_KP_PLUS );
	CHECK( keyFor( SDL_SCANCODE_A, SDLK_a, KMOD_NONE ) == 0 );

	// Keypad 2 and the dedicated down arrow can hold the same movement
	// action at once. Changed symbols and Num Lock cannot alter their releases.
	movementEvent( &state, SDL_SCANCODE_KP_2, SDLK_2, KMOD_NUM, 1 );
	movementEvent( &state, SDL_SCANCODE_DOWN, SDLK_DOWN, KMOD_NUM, 1 );
	CHECK( state.movementSources == 2 );
	movementEvent( &state, SDL_SCANCODE_KP_2, SDLK_DOWN, KMOD_NONE, 0 );
	CHECK( state.movementSources == 1 && state.held[K_DOWNARROW] );
	movementEvent( &state, SDL_SCANCODE_DOWN, SDLK_KP_2, KMOD_NONE, 0 );
	CHECK( state.movementSources == 0 );

	movementEvent( &state, SDL_SCANCODE_DOWN, SDLK_DOWN, KMOD_NONE, 1 );
	movementEvent( &state, SDL_SCANCODE_KP_2, SDLK_KP_2, KMOD_NONE, 1 );
	movementEvent( &state, SDL_SCANCODE_DOWN, SDLK_DOWN, KMOD_NUM, 0 );
	CHECK( state.movementSources == 1 && state.held[K_KP_DOWNARROW] );
	movementEvent( &state, SDL_SCANCODE_KP_2, SDLK_2, KMOD_NUM, 0 );
	CHECK( state.movementSources == 0 );

	return 0;
}
