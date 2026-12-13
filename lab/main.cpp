#include "config.hpp"
#include "gate.hpp"
#include "layout.hpp"
#include "model.hpp"
#include <windows.h>
#include <objidl.h>
#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <string>
#include <vector>

using namespace Gdiplus;
namespace layout = mg::layout;

namespace {

struct Shape {
    int count;
    int caps;
    const wchar_t* example;
};

constexpr int R = mg::CapReverse, H = mg::CapHigh, L = mg::CapLow, LP = mg::CapLowPlus, LM = mg::CapLowMinus;

const Shape shapes[] = {
    {3, R | L, L"Scout TUZ"},
    {3, R | H | L, L"ZiKZ 612H"},
    {4, R | L, L"Mercer 6x6R 230 default"},
    {4, R | L | LP | LM, L"M916A1 fine-tune"},
    {4, R | H | L, L"Special default"},
    {4, R | H | L | LP | LM, L"Scout off-road"},
    {5, R | L, L"Truck default"},
    {5, R | H | L, L"AAC 58DW"},
    {5, R | H | L | LP | LM, L"Special off-road"},
    {6, R | L, L"Padera STD4 default"},
    {6, R | H | L, L"Scout highway"},
    {6, R | H | L | LM, L"Mack Defense"},
    {6, R | H | L | LP | LM, L"Jangsu RX 600 off-road"},
    {7, R | H | L, L"Kenworth 963"},
    {7, R | H | L | LP | LM, L"Padera STD4 off-road"},
    {8, R | H | L, L"Truck high range"},
    {8, R | H | L | LP | LM, L"Derry Savior off-road"},
    {10, R | H | L, L"Wortek 250T highway"},
    {10, R | H | L | LP, L"HIB Billert M816 highway"},
    {12, R | H | L | LM, L"HIB Billert M816 high range"},
};

constexpr double tick_seconds = 0.004;
constexpr double anim_seconds = 1.0 / 3.0;
constexpr double radius = 28.0;
constexpr double end_radius = 14.0;
constexpr double line_width = 4.2;
constexpr double ring_width = 6.5;

struct Fade {
    std::wstring key;
    double age{};
};

struct Lab {
    HWND window{};
    std::filesystem::path ini;
    int shape{8};
    mg::Gate gate;
    mg::Tuning tuning;
    mg::Gear selected{};
    bool held{};
    bool grabbing_mouse{};
    double mouse_x{}, mouse_y{};
    double hud_x{}, hud_y{};
    double grab_age{10}, release_age{10};
    std::wstring highlighted;
    std::vector<Fade> fades;
    std::deque<std::wstring> events;
    std::uint64_t started{};
    bool show_hand{true};
    LARGE_INTEGER frequency{}, last{};
    double pending{};
};

Lab lab;

std::wstring name_of(mg::Gear gear) {
    const auto text = mg::describe(gear);
    return std::wstring(text.begin(), text.end());
}

std::wstring key_of(mg::Gear gear) {
    switch (gear.mode) {
    case mg::Mode::Forward: return L"g" + std::to_wstring(gear.number);
    case mg::Mode::Reverse: return L"r";
    case mg::Mode::High: return L"h";
    case mg::Mode::Low: return L"l";
    case mg::Mode::LowPlus: return L"lp";
    case mg::Mode::LowMinus: return L"lm";
    default: return L"n";
    }
}

void note(const std::wstring& text) {
    wchar_t stamp[32]{};
    std::swprintf(stamp, 32, L"%7.2f s  ", (GetTickCount64() - lab.started) / 1000.0);
    lab.events.push_front(stamp + text);
    while (lab.events.size() > 14) lab.events.pop_back();
}

void load_settings() {
    mg::load_config(lab.ini);
    lab.tuning.snap = mg::config().mouse.snap;
    lab.gate.tune(lab.tuning);
}

double sensitivity = 1.0;

void save_settings() {
    wchar_t value[32]{};
    std::swprintf(value, 32, L"%d", int(std::lround(sensitivity * 100)));
    WritePrivateProfileStringW(L"Mouse", L"Sensitivity", value, lab.ini.c_str());
    std::swprintf(value, 32, L"%d", int(std::lround(lab.tuning.snap)));
    WritePrivateProfileStringW(L"Mouse", L"SnapRadius", value, lab.ini.c_str());
    note(L"saved to " + lab.ini.filename().wstring());
}

void select_shape(int index) {
    const int total = int(std::size(shapes));
    lab.shape = (index % total + total) % total;
    lab.gate.configure(shapes[lab.shape].count, shapes[lab.shape].caps);
    lab.gate.tune(lab.tuning);
    lab.selected = {};
    lab.gate.place(lab.selected);
    lab.highlighted.clear();
    lab.fades.clear();
    lab.hud_x = lab.gate.x();
    lab.hud_y = lab.gate.y();
    note(std::wstring(L"gearbox: ") + shapes[lab.shape].example);
}

void set_capture(bool on) {
    if (on == lab.grabbing_mouse) return;
    lab.grabbing_mouse = on;
    if (on) {
        RECT rect{};
        GetClientRect(lab.window, &rect);
        MapWindowPoints(lab.window, nullptr, reinterpret_cast<POINT*>(&rect), 2);
        ClipCursor(&rect);
        while (ShowCursor(FALSE) >= 0) {
        }
    } else {
        ClipCursor(nullptr);
        while (ShowCursor(TRUE) < 0) {
        }
    }
}

bool down(int key) {
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

void tick() {
    const bool focused = GetForegroundWindow() == lab.window;
    const bool held = focused && (down(VK_SHIFT) || down(VK_LBUTTON));
    if (held && !lab.held) {
        lab.gate.grab();
        lab.grab_age = 0;
        note(L"grab");
    }
    if (!held && lab.held) {
        lab.gate.release();
        lab.release_age = 0;
    }
    lab.held = held;
    set_capture(held);
    double dx = lab.mouse_x * sensitivity, dy = lab.mouse_y * sensitivity;
    lab.mouse_x = lab.mouse_y = 0;
    if (held) {
        const double step = mg::config().keyboard.speed * tick_seconds;
        dx += (int(down(VK_RIGHT)) - int(down(VK_LEFT))) * step;
        dy += (int(down(VK_DOWN)) - int(down(VK_UP))) * step;
    }
    const bool moving = held && (dx || dy);
    if (moving) lab.gate.push(dx, dy);
    const mg::Gear gear = lab.gate.update(tick_seconds, held, moving);
    if (!(gear == lab.selected)) {
        lab.selected = gear;
        note(L"gear " + name_of(gear));
    }
}

Color mix(Color a, Color b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto channel = [t](BYTE x, BYTE y) { return BYTE(std::lround(x + (y - x) * t)); };
    return Color(channel(a.GetA(), b.GetA()), channel(a.GetR(), b.GetR()), channel(a.GetG(), b.GetG()), channel(a.GetB(), b.GetB()));
}

const Color grey(255, 190, 190, 190);
const Color white(255, 255, 255, 255);
const Color ink(255, 38, 38, 38);
const Color yellow(255, 214, 210, 104);

struct Canvas {
    Graphics& g;
    double scale;
    double ox, oy;
    PointF at(double x, double y) const { return PointF(REAL(ox + x * scale), REAL(oy + y * scale)); }
    REAL size(double units) const { return REAL(units * scale); }
};

FontFamily* family() {
    static FontFamily* chosen = nullptr;
    if (!chosen) {
        for (const wchar_t* name : {L"Bahnschrift SemiBold Condensed", L"Bahnschrift Condensed", L"Bahnschrift", L"Arial Narrow", L"Arial"}) {
            auto* candidate = new FontFamily(name);
            if (candidate->IsAvailable()) {
                chosen = candidate;
                break;
            }
            delete candidate;
        }
    }
    return chosen;
}

void text(Graphics& g, const std::wstring& value, PointF center, REAL size, Color color, bool centered = true) {
    Font font(family(), size, FontStyleBold, UnitPixel);
    StringFormat format;
    format.SetAlignment(centered ? StringAlignmentCenter : StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(color);
    g.DrawString(value.c_str(), -1, &font, PointF(center.X, center.Y + size * 0.04f), &format, &brush);
}

void line(const Canvas& c, double x1, double y1, double r1, double x2, double y2, double r2) {
    const double dx = x2 - x1, dy = y2 - y1, length = std::hypot(dx, dy);
    if (length <= r1 + r2) return;
    Pen pen(Color(255, 200, 200, 200), c.size(line_width));
    c.g.DrawLine(&pen, c.at(x1 + dx * r1 / length, y1 + dy * r1 / length), c.at(x2 - dx * r2 / length, y2 - dy * r2 / length));
}

double state_of(const std::wstring& key, bool& lit) {
    lit = key == lab.highlighted;
    for (const auto& fade : lab.fades) {
        if (fade.key == key) return fade.age / anim_seconds;
    }
    return 1.0;
}

void circle(const Canvas& c, const std::wstring& key, double x, double y) {
    bool lit = false;
    const double fade = state_of(key, lit);
    const PointF p = c.at(x, y);
    const REAL r = c.size(radius - ring_width / 2);
    if (lit) {
        SolidBrush fill(white);
        c.g.FillEllipse(&fill, p.X - c.size(radius), p.Y - c.size(radius), c.size(radius * 2), c.size(radius * 2));
    } else {
        Pen pen(mix(white, grey, fade), c.size(ring_width));
        c.g.DrawEllipse(&pen, p.X - r, p.Y - r, r * 2, r * 2);
    }
}

void circle_label(const Canvas& c, const std::wstring& key, const std::wstring& label, double x, double y) {
    bool lit = false;
    state_of(key, lit);
    text(c.g, label, c.at(x, y), c.size(34), lit ? ink : grey);
}

void dot(const Canvas& c, const std::wstring& key, const std::wstring& sign, double x, double y) {
    bool lit = false;
    const double fade = state_of(key, lit);
    const PointF p = c.at(x, y);
    SolidBrush fill(lit ? white : mix(white, grey, fade));
    c.g.FillEllipse(&fill, p.X - c.size(end_radius), p.Y - c.size(end_radius), c.size(end_radius * 2), c.size(end_radius * 2));
    text(c.g, sign, c.at(x + 36, y), c.size(34), Color(255, 120, 120, 120));
}

void draw_hud(Graphics& g, RectF area) {
    const auto& shape = shapes[lab.shape];
    const int columns = (shape.count + ((shape.caps & R) ? 1 : 0) + 1) / 2;
    const double right = layout::first_x + (columns - 1) * layout::column_spacing;
    const double left = (shape.caps & (L | LP | LM)) ? layout::low_x : layout::first_x;
    const double center = layout::first_x + ((columns - 1) / 2) * layout::column_spacing;
    const double fit = std::min(1.0, layout::fit_width / std::max(1.0, right - left + 2 * radius));
    const double scale = 1.05 * fit;
    const double width = (right - left + 2 * radius) * scale;
    Canvas c{g, scale, area.X + (area.Width - width) / 2 - (left - radius) * scale, area.Y + 40 - (layout::high_y - radius) * scale};

    const double r = radius;
    const double low = (shape.caps & L) ? r : 0;
    line(c, left, layout::rail_y, 0, center, layout::rail_y, r);
    line(c, center, layout::rail_y, r, right, layout::rail_y, 0);
    for (int n = 1; n <= shape.count; ++n) {
        const double x = layout::first_x + ((n - 1) / 2) * layout::column_spacing;
        line(c, x, layout::rail_y, x == center ? r : 0, x, (n - 1) % 2 ? layout::lower_y : layout::upper_y, r);
    }
    const double rx = layout::first_x + (shape.count / 2) * layout::column_spacing;
    if (shape.caps & R) line(c, rx, layout::rail_y, rx == center ? r : 0, rx, layout::lower_y, r);
    if (shape.caps & H) {
        line(c, layout::first_x, layout::upper_y, r, layout::high_x, layout::high_bend_y, 0);
        line(c, layout::high_x, layout::high_bend_y, 0, layout::high_x, layout::high_y, r);
    }
    if (shape.caps & (L | LP)) line(c, layout::low_x, layout::low_y, low, layout::low_x, layout::rail_y, 0);
    if (shape.caps & LP) line(c, layout::low_x, layout::low_plus_y, end_radius, layout::low_x, layout::low_y, low);
    if (shape.caps & LM) line(c, layout::low_x, layout::rail_y, 0, layout::low_x, layout::low_minus_y, end_radius);

    struct Item { std::wstring key, label; double x, y; };
    std::vector<Item> items;
    for (int n = 1; n <= shape.count; ++n) {
        items.push_back({L"g" + std::to_wstring(n), std::to_wstring(n), layout::first_x + ((n - 1) / 2) * layout::column_spacing,
                         (n - 1) % 2 ? layout::lower_y : layout::upper_y});
    }
    items.push_back({L"n", L"N", center, layout::rail_y});
    if (shape.caps & R) items.push_back({L"r", L"R", rx, layout::lower_y});
    if (shape.caps & H) items.push_back({L"h", L"H", layout::high_x, layout::high_y});
    if (shape.caps & L) items.push_back({L"l", L"L", layout::low_x, layout::low_y});
    for (const auto& item : items) circle(c, item.key, item.x, item.y);
    if (shape.caps & LP) dot(c, L"lp", L"+", layout::low_x, layout::low_plus_y);
    if (shape.caps & LM) dot(c, L"lm", L"−", layout::low_x, layout::low_minus_y);

    const bool releasing = lab.release_age < anim_seconds;
    if (lab.held || releasing) {
        const PointF p = c.at(lab.hud_x, lab.hud_y);
        Color knob = white;
        if (!lab.held) knob = mix(yellow, Color(0, 150, 150, 150), lab.release_age / anim_seconds);
        else if (lab.grab_age < anim_seconds) knob = mix(Color(255, 150, 150, 150), white, lab.grab_age / anim_seconds);
        double nearest = 1e30;
        for (const auto& item : items) nearest = std::min(nearest, std::hypot(lab.hud_x - item.x, lab.hud_y - item.y));
        const double t = std::clamp((nearest - radius * 0.3) / (radius * 0.9), 0.0, 1.0);
        knob = Color(BYTE(knob.GetA() * (0.25 + 0.75 * t * t * (3 - 2 * t))), knob.GetR(), knob.GetG(), knob.GetB());
        SolidBrush fill(knob);
        const REAL kr = c.size(radius);
        g.FillEllipse(&fill, p.X - kr, p.Y - kr, kr * 2, kr * 2);
        if (lab.held && lab.grab_age < anim_seconds) {
            const double t = lab.grab_age / anim_seconds;
            const REAL ring = c.size(radius * (4.0 - 3.0 * t * (2 - t)));
            Pen pen(mix(Color(160, 120, 120, 120), white, t), c.size(ring_width * 0.6));
            g.DrawEllipse(&pen, p.X - ring, p.Y - ring, ring * 2, ring * 2);
        }
    }
    for (const auto& item : items) circle_label(c, item.key, item.label, item.x, item.y);

    std::wstring footer = L"MANUAL ";
    switch (lab.selected.mode) {
    case mg::Mode::Forward: footer += std::to_wstring(lab.selected.number) + L"/" + std::to_wstring(shape.count); break;
    default: footer += name_of(lab.selected); break;
    }
    text(g, footer, c.at(center + layout::column_spacing / 2, layout::footer_y + 30), c.size(46), white);

    if (lab.show_hand && lab.held) {
        const PointF h = c.at(lab.gate.hand_x(), lab.gate.hand_y());
        Pen pen(Color(200, 90, 200, 255), 1.5f);
        g.DrawLine(&pen, h.X - 8, h.Y, h.X + 8, h.Y);
        g.DrawLine(&pen, h.X, h.Y - 8, h.X, h.Y + 8);
        const REAL snap = c.size(lab.tuning.snap);
        Pen ring(Color(70, 90, 200, 255), 1.0f);
        g.DrawEllipse(&ring, h.X - snap, h.Y - snap, snap * 2, snap * 2);
    }
}

void draw_panel(Graphics& g, RectF area) {
    const auto& shape = shapes[lab.shape];
    std::wstring caps;
    if (shape.caps & R) caps += L" R";
    if (shape.caps & H) caps += L" H";
    if (shape.caps & L) caps += L" L";
    if (shape.caps & LP) caps += L" L+";
    if (shape.caps & LM) caps += L" L−";
    wchar_t buffer[512]{};
    std::swprintf(buffer, 512,
                  L"Gearbox %d/%d: %ls\n%d gears, ranges%ls\n\nGear engaged: %ls\n\n"
                  L"Sensitivity  %d %%   (- / +)\nSnap radius  %.0f   ([ / ])\nKnob speed   %.0f   (, / .)\n\n"
                  L"Hold Shift or the left button and move the mouse.\nShift + arrow keys moves the lever too.\n"
                  L"Tab / Backspace: next / previous gearbox\nV: show or hide the hand marker\n"
                  L"F5: reload ini   S: save to ini\nSettings file: %ls",
                  lab.shape + 1, int(std::size(shapes)), shape.example, shape.count, caps.c_str(), name_of(lab.selected).c_str(),
                  int(std::lround(sensitivity * 100)), lab.tuning.snap, lab.tuning.speed, lab.ini.wstring().c_str());
    Font font(L"Segoe UI", 14, FontStyleRegular, UnitPixel);
    SolidBrush brush(Color(255, 225, 225, 225));
    g.DrawString(buffer, -1, &font, RectF(area.X, area.Y, area.Width, 330), nullptr, &brush);
    Font small(L"Consolas", 13, FontStyleRegular, UnitPixel);
    SolidBrush dim(Color(255, 170, 170, 170));
    REAL y = area.Y + 340;
    for (const auto& event : lab.events) {
        g.DrawString(event.c_str(), -1, &small, PointF(area.X, y), &dim);
        y += 17;
    }
}

void render() {
    RECT client{};
    GetClientRect(lab.window, &client);
    const int w = client.right, h = client.bottom;
    if (w <= 0 || h <= 0) return;
    Bitmap frame(w, h, PixelFormat32bppPARGB);
    Graphics g(&frame);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    LinearGradientBrush back(Point(0, 0), Point(0, h), Color(255, 46, 48, 44), Color(255, 26, 27, 25));
    g.FillRectangle(&back, 0, 0, w, h);
    SolidBrush plate(Color(150, 12, 12, 12));
    g.FillRectangle(&plate, 30, 30, w - 420, h - 60);
    draw_hud(g, RectF(30, 30, REAL(w - 420), REAL(h - 60)));
    draw_panel(g, RectF(REAL(w - 370), 30, 350, REAL(h - 60)));
    HDC dc = GetDC(lab.window);
    Graphics screen(dc);
    screen.DrawImage(&frame, 0, 0);
    ReleaseDC(lab.window, dc);
}

void animate(double seconds) {
    lab.grab_age += seconds;
    lab.release_age += seconds;
    const double k = std::min(1.0, seconds * 25);
    lab.hud_x += (lab.gate.x() - lab.hud_x) * k;
    lab.hud_y += (lab.gate.y() - lab.hud_y) * k;
    double best = 1e30, bx = lab.hud_x, by = lab.hud_y;
    const auto& nodes = lab.gate.nodes();
    for (const auto& [a, b] : lab.gate.edges()) {
        const auto p = nodes[a].point, q = nodes[b].point;
        const double ex = q.x - p.x, ey = q.y - p.y, span = ex * ex + ey * ey;
        const double t = std::clamp(((lab.hud_x - p.x) * ex + (lab.hud_y - p.y) * ey) / span, 0.0, 1.0);
        const double px = p.x + ex * t, py = p.y + ey * t, d = std::hypot(px - lab.hud_x, py - lab.hud_y);
        if (d < best) {
            best = d;
            bx = px;
            by = py;
        }
    }
    lab.hud_x = bx;
    lab.hud_y = by;
    const std::wstring key = key_of(lab.selected);
    if (key != lab.highlighted) {
        if (!lab.highlighted.empty()) lab.fades.push_back({lab.highlighted, 0});
        std::erase_if(lab.fades, [&](const Fade& f) { return f.key == key; });
        lab.highlighted = key;
    }
    for (auto& fade : lab.fades) fade.age += seconds;
    std::erase_if(lab.fades, [](const Fade& f) { return f.age > anim_seconds; });
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_INPUT: {
        RAWINPUT data{};
        UINT size = sizeof(data);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, &data, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
            data.header.dwType == RIM_TYPEMOUSE && !(data.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) && lab.held) {
            lab.mouse_x += data.data.mouse.lLastX;
            lab.mouse_y += data.data.mouse.lLastY;
        }
        break;
    }
    case WM_KEYDOWN:
        switch (wparam) {
        case VK_TAB: select_shape(lab.shape + 1); break;
        case VK_BACK: select_shape(lab.shape - 1); break;
        case VK_OEM_PLUS: case VK_ADD: sensitivity = std::min(10.0, sensitivity + 0.1); break;
        case VK_OEM_MINUS: case VK_SUBTRACT: sensitivity = std::max(0.1, sensitivity - 0.1); break;
        case VK_OEM_4: lab.tuning.snap = std::max(5.0, lab.tuning.snap - 2); lab.gate.tune(lab.tuning); break;
        case VK_OEM_6: lab.tuning.snap = std::min(80.0, lab.tuning.snap + 2); lab.gate.tune(lab.tuning); break;
        case VK_OEM_COMMA: lab.tuning.speed = std::max(200.0, lab.tuning.speed - 200); lab.gate.tune(lab.tuning); break;
        case VK_OEM_PERIOD: lab.tuning.speed = std::min(10000.0, lab.tuning.speed + 200); lab.gate.tune(lab.tuning); break;
        case 'V': lab.show_hand = !lab.show_hand; break;
        case VK_F5: load_settings(); sensitivity = mg::config().mouse.sensitivity; note(L"reloaded ini"); break;
        case 'S': save_settings(); break;
        case VK_ESCAPE: DestroyWindow(window); break;
        }
        return 0;
    case WM_KILLFOCUS:
        set_capture(false);
        break;
    case WM_DESTROY:
        set_capture(false);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

std::filesystem::path find_ini(int argc, wchar_t** argv) {
    if (argc > 1) return std::filesystem::absolute(argv[1]);
    wchar_t module[MAX_PATH]{};
    GetModuleFileNameW(nullptr, module, MAX_PATH);
    for (auto folder = std::filesystem::path(module).parent_path(); !folder.empty(); folder = folder.parent_path()) {
        if (std::filesystem::exists(folder / L"ManualGearbox.ini")) return folder / L"ManualGearbox.ini";
        if (folder == folder.parent_path()) break;
    }
    return std::filesystem::current_path() / L"ManualGearbox.ini";
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    lab.ini = find_ini(argc, argv);
    LocalFree(argv);
    GdiplusStartupInput startup;
    ULONG_PTR token{};
    GdiplusStartup(&token, &startup, nullptr);
    SetProcessDPIAware();

    WNDCLASSEXW type{};
    type.cbSize = sizeof(type);
    type.lpfnWndProc = procedure;
    type.hInstance = instance;
    type.hCursor = LoadCursor(nullptr, IDC_ARROW);
    type.lpszClassName = L"ManualGearboxLab";
    RegisterClassExW(&type);
    lab.window = CreateWindowExW(0, type.lpszClassName, L"Manual Gearbox Lab", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1180, 760,
                                 nullptr, nullptr, instance, nullptr);
    RAWINPUTDEVICE mouse{1, 2, 0, lab.window};
    RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    ShowWindow(lab.window, show);

    load_settings();
    sensitivity = mg::config().mouse.sensitivity;
    lab.started = GetTickCount64();
    select_shape(lab.shape);

    timeBeginPeriod(1);
    QueryPerformanceFrequency(&lab.frequency);
    QueryPerformanceCounter(&lab.last);
    MSG message{};
    for (;;) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                GdiplusShutdown(token);
                return 0;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const double elapsed = double(now.QuadPart - lab.last.QuadPart) / double(lab.frequency.QuadPart);
        lab.last = now;
        lab.pending = std::min(lab.pending + elapsed, 0.1);
        while (lab.pending >= tick_seconds) {
            tick();
            lab.pending -= tick_seconds;
        }
        animate(elapsed);
        render();
        Sleep(1);
    }
}
