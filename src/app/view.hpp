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
#include "app/library_panel.hpp"
#include "app/mesh.hpp"
#include "app/report.hpp"
#include "app/studio_face.hpp"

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
    void present();  // gives the picture to the screen
    // How long the screen shows a picture before it takes the next one. 0 if `present` waits for that.
    uint64_t beat_ns() const;
    SDL_Renderer* renderer() { return renderer_.get(); }
    const look::Font& font() const { return font_; }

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
    // A canvas in the window: that of the app, or the pad of the studio.
    struct Canvas {
        paint::Drawing& drawing;
        uint64_t no;  // of the drawing
        const paint::Camera& camera;
        Frame at;        // in pixels of the window
        double scale;    // and so many of them make up a unit
        uint32_t paper;  // its color, 0xRRGGBB
        static Canvas of(App& a);
    };
    // The part of a smaller copy of the canvas that is in sight.
    struct Sight {
        int level;
        int64_t left, top, w, h;
        // Calls f(key, where on the sheet) for every tile that has a part in it.
        template <class F>
        void each_tile(F f) const;
    };

    void draw_canvas(const Canvas& c);
    void draw_layers(paint::Drawing& d, const Sight& s, SDL_Texture* sheet);
    void draw_layer(paint::Drawing& d, size_t i, const Sight& s, float opacity, paint::Mix mix, bool atop);
    void put(SDL_Texture* t, const SDL_FRect* from, const SDL_FRect& to, float opacity, paint::Mix mix);
    void draw_flat(paint::Drawing& d, const Sight& s);
    void draw_refs(const Canvas& c, bool above);
    void draw_veil(const Canvas& c, const Sight& s, const SDL_FRect& from, const SDL_FRect& to);
    void draw_lines(const App& a);
    void draw_handles(const App& a, Mesh& mesh);
    void draw_panels(const App& a);
    void draw_studio(const Studio& s);
    void draw_front(const App& a);
    void darken(double w, double h);
    void draw_mesh(const Mesh& mesh);
    // `of` is what the face is made from.
    template <class Face, class From, class... More>
    void draw_pane(Pane<Face>& p, const From& of, const More&... more);
    template <class Face>
    void show_pane(const Pane<Face>& p, double x, double y, double scale);
    void set_cursor(Cursor c);
    void set_title(const App& a);
    void set_writing(bool on);

    Texture texture(SDL_TextureAccess access, int w, int h);
    // Something as big as the part of the canvas that is in sight, to put that together on.
    struct Ground {
        Texture texture;
        int w = 0, h = 0;
        int too_big = 0;  // for so many pictures already
    };
    SDL_Texture* ground_for(Ground& g, int64_t w, int64_t h);
    SDL_Texture* upload(const Site& at, const paint::Tile& tile);
    SDL_Texture* upload(const Site& at, const paint::Pixels& pixels, uint64_t rev);
    Slot* slot_for(const Site& at);
    SDL_Texture* upload_ref(const paint::Reference& r);
    Texture blank_tile();
    void keep_spare(Texture t);
    void forget_tiles();

    // In this order, as the last one goes first.
    Session session_;
    std::unique_ptr<SDL_Window, Drop<SDL_DestroyWindow>> window_;
    std::unique_ptr<SDL_Renderer, Drop<SDL_DestroyRenderer>> renderer_;
    std::array<std::unique_ptr<SDL_Cursor, Drop<SDL_DestroyCursor>>, 3> cursors_;
    int most_ = 1 << 24;  // pixels on a side of a texture
    look::Font font_;
    std::unordered_map<Site, Slot, SiteHash> tiles_;
    std::vector<Texture> spare_;                  // tiles without a use, for the next ones
    std::unordered_map<uint64_t, Texture> refs_;  // reference images by their ids
    uint64_t drawing_ = 0;                        // the number of the drawing that the tiles are from
    uint64_t now_ = 0;                            // counts the pictures
    // The tiles in sight are put together on this one, which then goes to the window as a whole. Tiles that are stretched
    // one by one show their edges.
    // On the second one is a layer with what is clipped to it before that, or what is beside the selected area, and the
    // last one is as big as the window.
    Ground sheet_, group_, veil_;
    // The ways of blending that only paint where there is nothing yet, or only where there is something, if the graphics
    // card has them.
    std::optional<SDL_BlendMode> under_, atop_;
    Pane<BarFace> bar_;
    Pane<BrushesFace> brushes_;
    Pane<ColorsFace> colors_;
    Pane<LayersFace> layers_;
    Pane<RefsFace> refs_panel_;
    Pane<LibraryFace> library_;
    Pane<DraggedFace> dragged_;
    Pane<ReportFace> report_;
    Pane<QuestionFace> question_;
    Pane<AreaFace> area_;
    Pane<NoteFace> note_;
    struct StudioPanes {
        Pane<studio_face::Bar> bar;
        Pane<studio_face::Sections> sections;
        Pane<studio_face::Settings> settings;
        Pane<studio_face::Words> words;
        Pane<studio_face::Foot> foot;
        Pane<studio_face::Question> question;
    };
    std::unique_ptr<StudioPanes> studio_;  // while it is open
    std::optional<Cursor> cursor_;
    std::string title_;
    bool waits_ = true;     // for the screen, with every picture
    bool writing_ = false;  // SDL tells what is typed
};

}  // namespace app
