// Ansicht des Archivs im Startmenü: Liste der gestrichenen Inhalte mit Abspielen (Film, Musik, Ton).
#pragma once

#include <filesystem>

struct SDL_Renderer;

namespace bs::archive {

// Zeichnet das Archiv als ImGui-Fenster über das ganze Startmenü; false, wenn es geschlossen wurde.
// Beim ersten Aufruf werden die Spieldaten durchsucht und Ton gestartet.
bool draw_view(SDL_Renderer *ren, const std::filesystem::path &game_dir, const char *autoplay = nullptr);
// Ton und Film anhalten, Audio wieder freigeben (vor dem Spielstart).
void close_view();

}  // namespace bs::archive
