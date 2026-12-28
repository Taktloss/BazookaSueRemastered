#include "launcher/archive_view.h"

#include <SDL3/SDL.h>

#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "audio/music.h"
#include "audio/wav.h"
#include "dos/vfs.h"
#include "gfx/flc.h"
#include "imgui.h"
#include "launcher/archive.h"
#include "platform/log.h"
#include "ui/style.h"

namespace bs::archive {
namespace {

struct State {
    bool ready = false;
    std::filesystem::path dir;
    std::vector<Item> items;
    int tab = 0;
    const Item *playing = nullptr;
    // Film
    gfx::Flc flc;
    SDL_Texture *tex = nullptr;
    std::vector<uint32_t> pixels;
    uint64_t next_frame = 0;
    // Ton
    uint32_t voice = 0;
};
std::unique_ptr<State> g;

void stop() {
    if (!g) return;
    if (g->voice) audio::mixer::stop(g->voice), g->voice = 0;
    audio::music::stop();
    audio::music::unload();
    if (g->tex) SDL_DestroyTexture(g->tex), g->tex = nullptr;
    g->playing = nullptr;
}

void play(SDL_Renderer *ren, const Item &it) {
    stop();
    g->playing = &it;
    switch (it.kind) {
        case Kind::Film:
            if (!g->flc.open(it.file)) {
                log::warn("Archiv: %s nicht lesbar", it.name.c_str());
                g->playing = nullptr;
                return;
            }
            g->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                                       g->flc.width(), g->flc.height());
            SDL_SetTextureScaleMode(g->tex, SDL_SCALEMODE_LINEAR);
            g->pixels.assign(size_t(g->flc.width()) * g->flc.height(), 0);
            g->next_frame = 0;
            break;
        case Kind::Music: {
            const std::string base = it.dos.substr(0, it.dos.rfind('.'));
            if (audio::music::load(it.dos, base + ".TXT", "C:\\PATCH\\")) {
                audio::music::set_volume(16);
                audio::music::start();
            }
            break;
        }
        case Kind::Speech:
        case Kind::Sound: {
            audio::Wav wav;
            if (audio::load_wav(it.file, &wav)) g->voice = audio::mixer::play(audio::mixer::convert(wav), 1, 1, false);
            break;
        }
    }
}

// Film weiterschalten und im verfügbaren Platz zeichnen.
void draw_film() {
    const uint64_t now = SDL_GetTicks();
    if (now >= g->next_frame) {
        if (!g->flc.next()) {
            stop();
            return;
        }
        g->flc.to_xrgb(g->pixels.data());
        SDL_UpdateTexture(g->tex, nullptr, g->pixels.data(), g->flc.width() * 4);
        g->next_frame = (g->next_frame ? g->next_frame : now) + g->flc.delay_ms();
        if (g->next_frame < now) g->next_frame = now;  // nach Pausen nicht nachholen
    }
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float sx = avail.x / float(g->flc.width()), sy = avail.y / float(g->flc.height());
    const float s = std::min(sx, sy);
    const ImVec2 size{g->flc.width() * s, g->flc.height() * s};
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - size.x) * 0.5f);
    ImGui::Image(ImTextureRef(reinterpret_cast<ImTextureID>(g->tex)), size);
}

const char *kind_label(Kind k) {
    switch (k) {
        case Kind::Film: return "Filme";
        case Kind::Music: return "Musik";
        case Kind::Speech: return "Sprache";
        default: return "Geräusche";
    }
}

}  // namespace

bool draw_view(SDL_Renderer *ren, const std::filesystem::path &game_dir, const char *autoplay) {
    if (!g || g->dir != game_dir) {
        close_view();
        g = std::make_unique<State>();
        g->dir = game_dir;
        g->items = scan(game_dir);
        // Musik liest über das DOS-Dateisystem des Ports (C:\MIDI\, C:\PATCH\)
        char *pref = SDL_GetPrefPath("BazookaSueRemastered", "BazookaSue");
        vfs::init(game_dir, pref ? std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(pref)))
                                 : std::filesystem::path("."));
        SDL_free(pref);
        audio::mixer::init();
        audio::music::init();
    }
    if (autoplay)
        for (const auto &it : g->items)
            if (it.name == autoplay) play(ren, it);
    bool open = true;
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("Archiv", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font_title(), ImGui::GetStyle().FontSizeBase * 2.2f);
    ImGui::TextColored(ImVec4{1.0f, 0.82f, 0.25f, 1}, "ARCHIV");
    ImGui::PopFont();
    ImGui::TextDisabled("Gestrichene Filme, Musik, Sprache und Geräusche: Dateien auf deiner CD, die das Spiel nie benutzt.");

    if (g->playing && g->playing->kind == Kind::Film) {
        ImGui::Separator();
        ImGui::Text("%s  (Bild %d von %d)", g->playing->name.c_str(), g->flc.frame_index(), g->flc.frames());
        ImGui::SameLine();
        if (ImGui::SmallButton("Stopp")) stop();
        else {
            ImGui::BeginChild("film", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.3f));
            draw_film();
            ImGui::EndChild();
        }
    } else if (ImGui::BeginTabBar("arten")) {
        for (int k = 0; k < 4; ++k) {
            int count = 0;
            for (const auto &it : g->items) count += int(it.kind) == k;
            char label[48];
            std::snprintf(label, sizeof label, "%s (%d)###k%d", kind_label(Kind(k)), count, k);
            if (!ImGui::BeginTabItem(label)) continue;
            ImGui::BeginChild("liste", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.3f));
            for (const auto &it : g->items) {
                if (int(it.kind) != k) continue;
                ImGui::PushID(&it);
                const bool active = g->playing == &it;
                if (ImGui::SmallButton(active ? "Stopp" : "Abspielen")) active ? stop() : play(ren, it);
                ImGui::SameLine();
                ImGui::TextUnformatted(it.name.c_str());
                if (!it.note.empty()) {
                    ImGui::Indent(ImGui::GetFontSize() * 5.5f);
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextDisabled("%s", it.note.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::Unindent(ImGui::GetFontSize() * 5.5f);
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (ImGui::Button("Zurück (Esc)", ImVec2(180, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) open = false;
    ImGui::End();
    if (!open) close_view();
    return open;
}

void close_view() {
    if (!g) return;
    stop();
    audio::music::shutdown();
    audio::mixer::shutdown();
    g.reset();
}

}  // namespace bs::archive
