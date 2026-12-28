#include "ui/style.h"

#include <SDL3/SDL.h>

#include "imgui.h"

namespace bs::ui {
namespace {

#include "ui/fonts.inc"

ImFont *g_text = nullptr, *g_title = nullptr;

}  // namespace

void apply_style() {
    const ImVec4 accent{0.89f, 0.24f, 0.56f, 1};
    ImGui::StyleColorsDark();
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = 0;
    s.FrameRounding = 6;
    s.GrabRounding = 6;
    s.FramePadding = {10, 6};
    s.ItemSpacing = {10, 10};
    s.WindowPadding = {28, 22};
    s.Colors[ImGuiCol_Tab] = {0.18f, 0.14f, 0.22f, 1};
    s.Colors[ImGuiCol_TabHovered] = accent;
    s.Colors[ImGuiCol_TabSelected] = {0.55f, 0.13f, 0.32f, 1};
    s.Colors[ImGuiCol_TabSelectedOverline] = accent;
    s.Colors[ImGuiCol_WindowBg] = {0.09f, 0.07f, 0.12f, 1};
    s.Colors[ImGuiCol_Button] = {0.55f, 0.13f, 0.32f, 1};
    s.Colors[ImGuiCol_ButtonHovered] = accent;
    s.Colors[ImGuiCol_ButtonActive] = {0.95f, 0.30f, 0.55f, 1};
    s.Colors[ImGuiCol_CheckMark] = {1.0f, 0.55f, 0.75f, 1};
    s.Colors[ImGuiCol_FrameBg] = {0.18f, 0.14f, 0.22f, 1};
    s.Colors[ImGuiCol_FrameBgHovered] = {0.26f, 0.19f, 0.31f, 1};
    s.Colors[ImGuiCol_PlotHistogram] = accent;
    s.Colors[ImGuiCol_Separator] = {0.35f, 0.25f, 0.40f, 1};
    s.Colors[ImGuiCol_Header] = {0.55f, 0.13f, 0.32f, 1};
    s.Colors[ImGuiCol_HeaderHovered] = accent;
    s.Colors[ImGuiCol_TitleBgActive] = {0.55f, 0.13f, 0.32f, 1};
}

void setup_fonts(SDL_Window *win, float size) {
    ImFontAtlas *atlas = ImGui::GetIO().Fonts;
    g_text = atlas->AddFontFromMemoryCompressedTTF(Text_compressed_data, int(Text_compressed_size));
    g_title = atlas->AddFontFromMemoryCompressedTTF(Title_compressed_data, int(Title_compressed_size));
    ImGui::GetIO().FontDefault = g_text;
    ImGui::GetStyle().FontSizeBase = size;
    ImGui::GetStyle().FontScaleDpi = SDL_GetWindowDisplayScale(win);
}

ImFont *font_title() { return g_title; }
ImFont *font_text() { return g_text; }

}  // namespace bs::ui
