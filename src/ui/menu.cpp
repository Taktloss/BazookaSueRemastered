#include "ui/menu.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

#include "imgui.h"
#include "ui/style.h"

namespace bs::ui::menu {
namespace {

constexpr ImU32 kPink = IM_COL32(226, 61, 143, 255), kPinkLight = IM_COL32(255, 140, 198, 255);
constexpr ImU32 kYellow = IM_COL32(255, 210, 63, 255), kTeal = IM_COL32(84, 224, 207, 255);
constexpr ImU32 kWhite = IM_COL32(255, 248, 252, 255), kGrey = IM_COL32(190, 178, 208, 255);
constexpr ImU32 kOff = IM_COL32(116, 104, 138, 255), kNight = IM_COL32(20, 13, 36, 255);
constexpr ImU32 kGood = IM_COL32(120, 226, 140, 255), kBad = IM_COL32(255, 122, 122, 255);

ImDrawList *dl = nullptr;
ImVec2 g_origin;           // linke obere Ecke des 16:9-Kastens
float u = 7.2f;            // 1 % der Kastenhöhe
float g_x = 0, g_y = 0, g_w = 0;  // Lage der nächsten Zeile (in u)

// Genau eine Markierung für alle Geräte
std::string g_page;
int g_focus = 0, g_row = 0;
bool g_mouse = false;             // Maus zuletzt benutzt
std::vector<bool> g_usable;       // Zeilen des letzten Bildes: wählbar?
std::vector<bool> g_usable_now;
bool g_enter = false, g_left = false, g_right = false, g_back = false, g_click = false;
int g_tab_step = 0;
std::string g_help;

ImVec2 at(float x, float y) { return {g_origin.x + x * u, g_origin.y + y * u}; }

float width(ImFont *f, float size, const char *s) { return f->CalcTextSizeA(size * u, FLT_MAX, 0, s).x / u; }

void write(ImFont *f, float size, float x, float y, ImU32 c, const char *s) { dl->AddText(f, size * u, at(x, y), c, s); }

// Zu lange Texte (Pfade) vorn kürzen: das Ende ist das Wichtige.
std::string fit(ImFont *f, float size, std::string s, float max) {
    if (width(f, size, s.c_str()) <= max) return s;
    while (!s.empty() && width(f, size, ("…" + s).c_str()) > max) {
        size_t n = 1;
        while (n < s.size() && (uint8_t(s[n]) & 0xC0) == 0x80) ++n;  // ganze UTF-8-Zeichen
        s.erase(0, n);
    }
    return "…" + s;
}

// Markierung wie das Logo: links Pixelstufen, rechts rund.
void bar(float x, float y, float w, float h, ImU32 c) {
    static const int step[6] = {2, 1, 0, 0, 1, 2};
    const float cell = h / 6;
    const ImVec2 a = at(x + 2 * cell, y), b = at(x + w, y + h);
    dl->AddRectFilled(a, b, c, h * u * 0.5f, ImDrawFlags_RoundCornersRight);
    for (int i = 0; i < 6; ++i) {
        // auf ganze Pixel runden, sonst zeigen sich Fugen zwischen den Stufen
        const ImVec2 p = at(x + float(step[i]) * cell, y + float(i) * cell);
        const float y1 = std::round(at(0, y + float(i + 1) * cell).y);
        if (step[i] < 2) dl->AddRectFilled({std::round(p.x), std::round(p.y)}, {a.x + 1, y1}, c);
    }
}

struct Row {
    bool focused = false, pressed = false;
    float x = 0, y = 0, w = 0, h = 0;
    bool left = false, right = false;  // Klick bzw. Pfeiltaste auf den Wert
};

Row row(float h, bool enabled) {
    Row r{false, false, g_x, g_y, g_w, h, false, false};
    const int index = g_row++;
    g_usable_now.push_back(enabled);
    const bool hover = ImGui::IsMouseHoveringRect(at(g_x, g_y), at(g_x + g_w, g_y + h), false);
    if (enabled && hover && g_mouse) g_focus = index;
    r.focused = enabled && g_focus == index;
    if (r.focused) {
        r.pressed = g_enter || (g_click && hover);
        r.left = g_left;
        r.right = g_right;
    }
    g_y += h;
    return r;
}

// Zeile mit Namen; gibt die x-Kante zurück, an der der Wert rechtsbündig endet.
constexpr float kRowH = 6.4f, kText = 3.1f;
Row named_row(const char *name, const char *help, bool enabled) {
    const Row r = row(kRowH, enabled);
    if (r.focused) {
        bar(r.x, r.y + 0.3f, r.w, r.h - 0.6f, kPink);
        g_help = help ? help : "";
    }
    write(font_text(), kText, r.x + 3, r.y + 1.3f, enabled ? kWhite : kOff, name);
    return r;
}

void step_focus(int dir) {
    const int n = int(g_usable.size());
    for (int i = 0, f = g_focus; i < n; ++i) {
        f = (f + dir + n) % n;
        if (g_usable[size_t(f)]) {
            g_focus = f;
            return;
        }
    }
}

}  // namespace

void begin(const char *page, const Backdrop &back) {
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("Menü", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                                      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar(2);
    dl = ImGui::GetWindowDrawList();
    const ImVec2 p = vp->Pos, s = vp->Size, e{p.x + s.x, p.y + s.y};
    const float h = std::max(1.0f, std::min(s.y, s.x * 9 / 16));
    u = h / 100;
    g_origin = {p.x + (s.x - h * 16 / 9) / 2, p.y + (s.y - h) / 2};

    if (back.over_game) {
        dl->AddRectFilled(p, e, IM_COL32(12, 7, 24, 205));
    } else {
        dl->AddRectFilledMultiColor(p, e, IM_COL32(43, 29, 74, 255), IM_COL32(43, 29, 74, 255), kNight, kNight);
        if (back.picture && back.h > 0) {
            // Bild füllt das Fenster (Überstand abschneiden) und verschwindet nach links im Dunkeln
            const float k = std::max(s.x / back.w, s.y / back.h), uw = s.x / (back.w * k), uh = s.y / (back.h * k);
            dl->AddImage(ImTextureRef(reinterpret_cast<ImTextureID>(back.picture)), p, e, {(1 - uw) / 2, (1 - uh) / 2},
                         {(1 + uw) / 2, (1 + uh) / 2});
            const ImU32 dark = IM_COL32(20, 13, 36, 238), clear = IM_COL32(20, 13, 36, 50);
            dl->AddRectFilledMultiColor(p, {p.x + s.x * 0.8f, e.y}, dark, clear, clear, dark);
            dl->AddRectFilled({p.x + s.x * 0.8f, p.y}, e, clear);
            dl->AddRectFilledMultiColor({p.x, e.y - s.y * 0.2f}, e, IM_COL32(20, 13, 36, 0), IM_COL32(20, 13, 36, 0),
                                        IM_COL32(20, 13, 36, 230), IM_COL32(20, 13, 36, 230));
        }
    }

    const ImGuiIO &io = ImGui::GetIO();
    if (g_page != page) {
        static std::map<std::string, int> last;  // beim Zurückgehen steht die Markierung, wo sie war
        last[g_page] = g_focus;
        g_page = page;
        g_focus = last.contains(g_page) ? last[g_page] : 0;
        g_usable.clear();
    }
    const auto key = [](ImGuiKey k, bool repeat = false) { return ImGui::IsKeyPressed(k, repeat); };
    const bool up = key(ImGuiKey_UpArrow, true), down = key(ImGuiKey_DownArrow, true);
    g_left = key(ImGuiKey_LeftArrow), g_right = key(ImGuiKey_RightArrow);
    g_enter = !io.KeyAlt && (key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter) || key(ImGuiKey_Space));
    g_back = key(ImGuiKey_Escape) || key(ImGuiKey_Backspace);
    g_tab_step = int(key(ImGuiKey_E) || key(ImGuiKey_PageDown)) - int(key(ImGuiKey_Q) || key(ImGuiKey_PageUp));
    g_click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    // Eine ruhende Maus holt die Markierung nicht zurück
    if (up || down || g_left || g_right || g_enter || g_tab_step) g_mouse = false;
    if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || g_click) g_mouse = true;
    if (!g_usable.empty()) {
        if (g_focus >= int(g_usable.size())) g_focus = int(g_usable.size()) - 1;
        if (!g_usable[size_t(g_focus)]) step_focus(1);
        if (up) step_focus(-1);
        if (down) step_focus(1);
    }
    g_row = 0;
    g_usable_now.clear();
    g_help.clear();
}

void end(const std::string &status, const char *hints) {
    write(font_text(), 2.6f, 6, 94, kGrey, status.c_str());
    write(font_text(), 2.6f, 171.7f - width(font_text(), 2.6f, hints), 94, kGrey, hints);
    g_usable = g_usable_now;
    ImGui::End();
}

bool back_pressed() { return g_back; }

void logo(float x, float y, float h) {
    // Blase wie docs/logo: linke Hälfte Pixel, rechte Hälfte glatt
    const float r = h * 0.5f, cx = x + r, cy = y + r;
    dl->PushClipRect(at(cx, y - 1), at(cx + r + 1, y + h + 1), true);
    dl->AddCircleFilled(at(cx, cy), r * u, kPink, 64);
    dl->AddCircleFilled(at(cx + r * 0.28f, cy - r * 0.30f), r * 0.55f * u, IM_COL32(255, 140, 198, 70), 48);
    dl->AddCircleFilled(at(cx + r * 0.34f, cy - r * 0.42f), r * 0.13f * u, IM_COL32(255, 236, 246, 255), 24);
    dl->PopClipRect();
    const int n = 7;
    const float cell = r / float(n), edge = std::round(at(cx, 0).x);
    for (int j = 0; j < 2 * n; ++j)
        for (int i = 0; i < n; ++i) {
            const float px = -r + (float(i) + 0.5f) * cell, py = -r + (float(j) + 0.5f) * cell;
            if (px * px + py * py > r * r) continue;
            const float d = float(i + j);  // Schatten nach unten rechts, wie im Logo
            const ImU32 c = j >= 2 * n - 3 ? IM_COL32(163, 33, 95, 255) : d > float(n) * 1.9f ? kPink : kPinkLight;
            const ImVec2 a = at(cx - r + float(i) * cell, y + float(j) * cell), b = at(cx - r + float(i + 1) * cell, y + float(j + 1) * cell);
            dl->AddRectFilled({std::round(a.x), std::round(a.y)}, {i == n - 1 ? edge : std::round(b.x), std::round(b.y)}, c);
        }
    const float tx = x + h * 1.16f, big = h * 0.78f, o = big * 0.045f;
    for (int k = 0; k < 16; ++k) {
        const float a = float(k) * 0.3927f;
        write(font_title(), big, tx + std::cos(a) * o, y - h * 0.10f + std::sin(a) * o, kNight, "BAZOOKA SUE");
    }
    write(font_title(), big, tx, y - h * 0.10f, kYellow, "BAZOOKA SUE");
    write(font_title(), h * 0.27f, tx + h * 0.03f, y + h * 0.70f, kTeal, "REMASTERED");
}

void place(float x, float y, float w) { g_x = x, g_y = y, g_w = w; }
void space(float n) { g_y += n; }

void card(float h) {
    dl->AddRectFilled(at(g_x - 3, g_y - 3), at(g_x + g_w + 3, g_y + h + 3), IM_COL32(26, 17, 46, 226), 2.0f * u);
    dl->AddRect(at(g_x - 3, g_y - 3), at(g_x + g_w + 3, g_y + h + 3), IM_COL32(120, 84, 160, 120), 2.0f * u, 0.2f * u);
}

bool entry(const char *name, bool enabled) {
    constexpr float size = 5.6f;
    const float full = g_w;
    g_w = width(font_title(), size, name) + 9;
    const Row r = row(8.4f, enabled);
    g_w = full;
    if (r.focused) bar(r.x, r.y + 0.4f, r.w, r.h - 0.8f, kPink);
    write(font_title(), size, r.x + 4, r.y + 1.0f, !enabled ? kOff : r.focused ? kWhite : kGrey, name);
    return r.pressed;
}

void title(const char *t) {
    write(font_title(), 6.4f, g_x, g_y, kYellow, t);
    g_y += 10;
}

void tabs(std::initializer_list<const char *> names, int *current) {
    const int n = int(names.size());
    if (g_tab_step) *current = (*current + g_tab_step + n) % n;
    float x = g_x;
    int i = 0;
    for (const char *name : names) {
        const float w = width(font_title(), 3.6f, name);
        const bool on = i == *current, hover = ImGui::IsMouseHoveringRect(at(x - 1, g_y), at(x + w + 1, g_y + 6), false);
        write(font_title(), 3.6f, x, g_y, on ? kWhite : hover ? kPinkLight : kOff, name);
        if (on) dl->AddRectFilled(at(x, g_y + 5.4f), at(x + w, g_y + 6.0f), kTeal);
        if (hover && g_click) *current = i;
        x += w + 6;
        ++i;
    }
    g_y += 11;
}

bool toggle(const char *name, bool *value, const char *help) {
    const Row r = named_row(name, help, true);
    const bool changed = r.pressed || (r.left && *value) || (r.right && !*value);
    if (changed) *value = !*value;
    const float w = 7, h = 3.4f, x = r.x + r.w - w - 3, y = r.y + (r.h - h) / 2;
    dl->AddRectFilled(at(x, y), at(x + w, y + h), *value ? kTeal : IM_COL32(74, 60, 98, 255), h * u / 2);
    dl->AddCircleFilled(at(*value ? x + w - h / 2 : x + h / 2, y + h / 2), h * 0.38f * u, *value ? kNight : kGrey, 24);
    const char *word = *value ? "An" : "Aus";
    write(font_text(), kText, x - 2 - width(font_text(), kText, word), r.y + 1.3f, kWhite, word);
    return changed;
}

bool choice(const char *name, int *value, std::initializer_list<const char *> options, const char *help) {
    const Row r = named_row(name, help, true);
    const int n = int(options.size()), before = *value;
    const float xr = r.x + r.w - 3, box = 40, y = r.y + r.h / 2, a = 1.0f;
    int step = int(r.right) - int(r.left);
    if (r.pressed) {
        // Klick auf den linken Pfeil blättert zurück, alles andere vor
        const float mx = (ImGui::GetIO().MousePos.x - g_origin.x) / u;
        step = g_click && mx > xr - box - 2 && mx < xr - box + 4 ? -1 : 1;
    }
    *value = (std::clamp(before, 0, n - 1) + step + n) % n;
    const ImU32 c = r.focused ? kWhite : kOff;
    dl->AddTriangleFilled(at(xr - box, y), at(xr - box + 1.6f, y - a), at(xr - box + 1.6f, y + a), c);
    dl->AddTriangleFilled(at(xr, y), at(xr - 1.6f, y + a), at(xr - 1.6f, y - a), c);
    const char *word = options.begin()[*value];
    write(font_text(), kText, xr - box / 2 - width(font_text(), kText, word) / 2, r.y + 1.3f, kWhite, word);
    return *value != before;
}

bool action(const char *name, const std::string &value, const char *help, bool enabled) {
    const Row r = named_row(name, help, enabled);
    const float left = r.x + 5 + width(font_text(), kText, name) + 3, xr = r.x + r.w - 3;
    const std::string s = value.empty() ? value : fit(font_text(), 2.7f, value, xr - left);
    write(font_text(), 2.7f, xr - width(font_text(), 2.7f, s.c_str()), r.y + 1.45f, !enabled ? kOff : r.focused ? kWhite : kGrey, s.c_str());
    return r.pressed;
}

void info(const char *name, const char *value) {
    write(font_text(), 2.8f, g_x + 3, g_y + 0.6f, kYellow, name);
    write(font_text(), 2.8f, g_x + 44, g_y + 0.6f, kWhite, value);
    g_y += 5.2f;
}

void text(const std::string &s, Tone tone) {
    const ImU32 c = tone == Tone::Good ? kGood : tone == Tone::Bad ? kBad : kGrey;
    const ImVec2 size = font_text()->CalcTextSizeA(2.7f * u, FLT_MAX, (g_w - 6) * u, s.c_str());
    dl->AddText(font_text(), 2.7f * u, at(g_x + 3, g_y + 0.6f), c, s.c_str(), nullptr, (g_w - 6) * u);
    g_y += size.y / u + 1.6f;
}

void help_line() {
    if (!g_help.empty()) text(g_help);
}

void progress(float part, const char *label) {
    const float h = 3.0f, x = g_x + 3, w = g_w - 6;
    part = std::clamp(part, 0.0f, 1.0f);
    dl->AddRectFilled(at(x, g_y), at(x + w, g_y + h), IM_COL32(74, 60, 98, 255), h * u / 2);
    if (part * w > h) dl->AddRectFilled(at(x, g_y), at(x + w * part, g_y + h), kPink, h * u / 2);
    g_y += h + 0.6f;
    text(label);
}

}  // namespace bs::ui::menu
