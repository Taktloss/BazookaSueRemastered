#include "platform/app_icon.h"

#include <SDL3/SDL.h>

namespace bs::app_icon {
namespace {

const unsigned char kPng[] = {
#include "platform/app_icon.inc"
};

}  // namespace

void set(SDL_Window *win) {
    SDL_IOStream *io = SDL_IOFromConstMem(kPng, sizeof kPng);
    if (SDL_Surface *s = io ? SDL_LoadPNG_IO(io, true) : nullptr) {
        SDL_SetWindowIcon(win, s);
        SDL_DestroySurface(s);
    }
}

}  // namespace bs::app_icon
