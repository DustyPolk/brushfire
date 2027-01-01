// The app in a window that nobody sees.
#pragma once

#include <memory>

#include "app/desk.hpp"
#include "doctest.h"

namespace app {

struct Hidden : Desk {
    explicit Hidden(int w = 800, int h = 600) : Desk((SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE), find_font()), w, h) {}

    // What the next picture has at some place, as 0xRRGGBB.
    uint32_t seen(int x, int y) {
        app.tick(1);
        view.draw(app);
        const SDL_Rect one{x, y, 1, 1};
        const std::unique_ptr<SDL_Surface, Drop<SDL_DestroySurface>> s(SDL_RenderReadPixels(view.renderer(), &one));
        REQUIRE(s);
        uint8_t r = 0, g = 0, b = 0;
        REQUIRE(SDL_ReadSurfacePixel(s.get(), 0, 0, &r, &g, &b, nullptr));
        return uint32_t(r) << 16 | uint32_t(g) << 8 | b;
    }
    // Brushes are read beside the app. Most tests are about what comes of that.
    void picked(Picking picking, const std::string& path) {
        Desk::picked(picking, path);
        wait_for_brushes();
    }
    void presses(SDL_Keycode key, SDL_Keymod mods = 0) {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = key;
        e.key.mod = mods;
        take(e);
    }
};

}  // namespace app
