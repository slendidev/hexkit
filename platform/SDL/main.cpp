#ifdef __ANDROID__
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL_main.h>

import HexKit.SDL;

#ifdef __ANDROID__
extern "C" __attribute__((visibility("default"))) int SDL_main(int, char **)
#else
int main(int, char **)
#endif
{
	HexKit::run_sdl();
	return 0;
}
