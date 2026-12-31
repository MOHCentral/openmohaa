#ifndef SDL_KEYPAD_H
#define SDL_KEYPAD_H

#ifdef USE_INTERNAL_SDL_HEADERS
#include "SDL.h"
#else
#include <SDL.h>
#endif

#include "../client/keycodes.h"

// SDL key symbols can change with Num Lock or other modifiers. Use the
// physical key for keypad and arrow bindings so keyup releases keydown.
static inline keyNum_t IN_PhysicalNavigationKey( SDL_Scancode scancode )
{
	switch( scancode )
	{
		case SDL_SCANCODE_KP_7:         return K_KP_HOME;
		case SDL_SCANCODE_KP_8:         return K_KP_UPARROW;
		case SDL_SCANCODE_KP_9:         return K_KP_PGUP;
		case SDL_SCANCODE_KP_4:         return K_KP_LEFTARROW;
		case SDL_SCANCODE_KP_5:         return K_KP_5;
		case SDL_SCANCODE_KP_6:         return K_KP_RIGHTARROW;
		case SDL_SCANCODE_KP_1:         return K_KP_END;
		case SDL_SCANCODE_KP_2:         return K_KP_DOWNARROW;
		case SDL_SCANCODE_KP_3:         return K_KP_PGDN;
		case SDL_SCANCODE_KP_0:         return K_KP_INS;
		case SDL_SCANCODE_KP_PERIOD:    return K_KP_DEL;
		case SDL_SCANCODE_KP_ENTER:     return K_KP_ENTER;
		case SDL_SCANCODE_KP_DIVIDE:    return K_KP_SLASH;
		case SDL_SCANCODE_KP_MULTIPLY:  return K_KP_STAR;
		case SDL_SCANCODE_KP_MINUS:     return K_KP_MINUS;
		case SDL_SCANCODE_KP_PLUS:      return K_KP_PLUS;
		case SDL_SCANCODE_NUMLOCKCLEAR: return K_KP_NUMLOCK;
		case SDL_SCANCODE_LEFT:        return K_LEFTARROW;
		case SDL_SCANCODE_RIGHT:       return K_RIGHTARROW;
		case SDL_SCANCODE_UP:          return K_UPARROW;
		case SDL_SCANCODE_DOWN:        return K_DOWNARROW;
		default:                       return (keyNum_t)0;
	}
}

#endif
