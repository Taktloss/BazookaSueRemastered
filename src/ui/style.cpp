#include "ui/style.h"

#include <SDL3/SDL.h>

#include "imgui.h"

namespace bs::ui {

void apply_style() {
    const ImVec4 accent{0.85f, 0.20f, 0.45f, 1};
    ImGui::StyleColorsDark();
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = 0;
    s.FrameRounding = 6;
    s.GrabRounding = 6;
    s.FramePadding = {10, 6};
    s.ItemSpacing = {10, 10};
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
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImGui::GetStyle().FontSizeBase = size;
    ImGui::GetStyle().FontScaleDpi = SDL_GetWindowDisplayScale(win);
}

void heading(const char *text) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.65f, 0.80f, 1});
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::Separator();
}

}  // namespace bs::ui
