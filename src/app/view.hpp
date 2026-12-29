// The picture in the window: the canvas, the panels in front of it, and the ring around the pointer.
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/app.hpp"
#include "app/faces.hpp"
#include "app/mesh.hpp"

namespace app {

// SDL could not do something. It reads like "cannot open a window: WHY".
struct NoWindow : std::runtime_error {
    explicit NoWindow(const std::string& what) : runtime_error("cannot " + what + ": " + SDL_GetError()) {}
};

// What SDL gives is given back in the end.
template <auto drop>
struct Drop {
    template <class T>
    void operator()(T* t) const { drop(t); }
};
using Texture = std::unique_ptr<SDL_Texture, Drop<SDL_DestroyTexture>>;

class View {
public:
    View(look::Font font, int w, int h);  // opens a window of w by h units. Throws NoWindow

    // The size of the window in pixels, and how many of them make up a unit.
    struct Size {
        double w, h, scale;
    };
    Size size() const;
    double density() const;  // pixels to one of the units that the pointer's place is told in
    void turn_fullscreen();  // on or off
    void draw(App& a);
    void present();  // waits for the screen to take the picture
    SDL_Renderer* renderer() { return renderer_.get(); }

private:
    struct Session {  // with SDL
        Session();
        ~Session() { SDL_Quit(); }
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;
    };
    // A tile of a layer, or of one of its smaller copies.
    struct Site {
        uint64_t layer;
        int level;
        paint::Key key;
        bool operator==(const Site&) const = default;
    };
    struct SiteHash {
        size_t operator()(const Site& s) const { return paint::KeyHash()(s.key) ^ size_t((s.layer * 8 + uint64_t(s.level)) * 0x9e3779b97f4a7c15u); }
    };
    // The graphics card's copy of a tile, and when it was last on the screen.
    struct Slot {
        Texture texture;
        uint64_t rev, seen;
    };
    // A panel on the graphics card. It is drawn again when its face changes.
    template <class Face>
    struct Pane {
        std::optional<Face> face;
        Texture texture;
        int w = 0, h = 0;
        double edge = 0;
    };
    // The part of a smaller copy of the canvas that is in sight.
    struct Sight {
        int level;
        int64_t left, top, w, h;
        // Calls f(key, where on the sheet) for every tile that has a part in it.
        template <class F>
        void each_tile(F f) const;
    };

    void draw_canvas(App& a);
    void draw_layer(paint::Drawing& d, size_t i, const Sight& s);
    void draw_flat(paint::Drawing& d, const Sight& s);
    void draw_refs(const App& a, bool above);
    void draw_lines(const App& a);
    void draw_handles(const App& a, Mesh& mesh);
    void draw_panels(const App& a);
    template <class Face, class... More>
    void draw_pane(Pane<Face>& p, const App& a, const More&... more);
    template <class Face>
    void show_pane(const Pane<Face>& p, double x, double y, double scale);
    void set_cursor(Cursor c);
    void set_title(const App& a);
    void set_writing(bool on);

    Texture texture(SDL_TextureAccess access, int w, int h);
    SDL_Texture* sheet_for(int w, int h);
    SDL_Texture* upload(const Site& at, const paint::Pixels& pixels, uint64_t rev);
    SDL_Texture* upload_ref(const paint::Reference& r);
    Texture blank_tile();
    void keep_spare(Texture t);
    void forget_tiles();

    // In this order, as the last one goes first.
    Session session_;
    std::unique_ptr<SDL_Window, Drop<SDL_DestroyWindow>> window_;
    std::unique_ptr<SDL_Renderer, Drop<SDL_DestroyRenderer>> renderer_;
    std::array<std::unique_ptr<SDL_Cursor, Drop<SDL_DestroyCursor>>, 3> cursors_;
    look::Font font_;
    Samples samples_;
    std::unordered_map<Site, Slot, SiteHash> tiles_;
    std::vector<Texture> spare_;                  // tiles without a use, for the next ones
    std::unordered_map<uint64_t, Texture> refs_;  // reference images by their ids
    uint64_t drawing_ = 0;                        // the number of the drawing that the tiles are from
    uint64_t now_ = 0;                            // counts the pictures
    // The tiles in sight are put together on this one, which then goes to the window as a whole. Tiles that are stretched
    // one by one show their edges.
    Texture sheet_;
    int sheet_w_ = 0, sheet_h_ = 0;
    // The way of blending that only paints where there is nothing yet, if the graphics card has it.
    std::optional<SDL_BlendMode> under_;
    Pane<BarFace> bar_;
    Pane<BrushesFace> brushes_;
    Pane<ColorsFace> colors_;
    Pane<LayersFace> layers_;
    Pane<RefsFace> refs_panel_;
    Pane<QuestionFace> question_;
    Pane<NoteFace> note_;
    std::optional<Cursor> cursor_;
    std::string title_;
    bool writing_ = false;  // SDL tells what is typed
};

}  // namespace app
