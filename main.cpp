#include "scenery.hpp"
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#include <fstream>
#include <iostream>
#include <filesystem>

namespace ui = ImGui;
constexpr int limit = 48;
const char *filename = "ridgeline.track";
bool valid(const std::string &code) {
    return !code.empty() && code.size() <= limit && code.find_first_not_of("SLROH") == std::string::npos;
}
int test() {
    Course c(demo);
    if (!c.closed || !valid(demo) || valid("SX") || valid("") || valid(std::string(limit + 1, 'S')))
        return 1;
    for (float s = 0; s < c.length(); s += .2f) {
        Frame a = c.sample(s);
        if (!(length(a.up()) > .999f && distance(a.p, c.sample(s + .2f).p) < .201f))
            return 2;
    }
    Race slow;
    slow.s = c.path[c.ends[2]].s + 58;
    slow.v = 6;
    slow.step(c, .01, 0, 0, 0);
    if (slow.state != State::Falling)
        return 3;
    float startHeight = slow.body.p.y;
    for (int i = 0; i < 120; ++i)
        slow.step(c, 1.f / 120, 1, 0, 1);
    if (slow.state != State::Falling || slow.body.p.y >= startHeight - 3)
        return 6;
    for (int i = 0; i < 600; ++i)
        slow.step(c, 1.f / 120, 1, 0, 1);
    if (slow.state != State::Crashed || slow.v != 0 || slow.body.up().y >= 0)
        return 7;
    Race stalled;
    stalled.s = c.path[c.ends[2]].s + 25;
    for (int i = 0; i < 60; ++i)
        stalled.step(c, 1.f / 120, 0, 1, 0);
    if (stalled.state != State::Falling || stalled.velocity.y >= 0)
        return 10;
    Race straight;
    for (int i = 0; i < 2400; ++i)
        straight.step(c, 1.f / 120, 1, 0, 0);
    if (straight.state != State::Crashed || straight.yaw != 0 || straight.s < c.path[c.ends[5]].s ||
        straight.s >= c.path[c.ends[6]].s || straight.side != -1)
        return 8;
    Race tap;
    tap.v = 7;
    tap.x = 4.4f;
    tap.yaw = .4f;
    tap.step(c, .01f, 1, 0, 0);
    if (tap.state != State::Driving || tap.v != 0)
        return 9;
    Race race;
    for (int i = 0; i < 12000 && race.state == State::Driving; i++) {
        float desired = c.sample(race.s + race.v * .1f).heading - .05f * race.x;
        float steer = clamp((desired - race.yaw) * 9.f, -1.f, 1.f);
        race.step(c, 1.f / 120, 1, 0, steer);
    }
    if (race.state != State::Finished || race.time > 45)
        return 4;
    if (!Course("LLLL").closed || Course("SOH").closed)
        return 5;
    return 0;
}
void style() {
    auto &s = ui::GetStyle();
    s.WindowRounding = 10;
    s.FrameRounding = 5;
    s.WindowPadding = {18, 15};
    s.FramePadding = {10, 7};
    s.WindowBorderSize = 0;
    s.FontSizeBase = 16;
    s.Colors[ImGuiCol_WindowBg] = {.028, .052, .076, .91};
    s.Colors[ImGuiCol_Button] = {.12, .2, .26, 1};
    s.Colors[ImGuiCol_ButtonHovered] = {.21, .36, .43, 1};
    s.Colors[ImGuiCol_Header] = {.05, .41, .4, 1};
    s.Colors[ImGuiCol_PlotHistogram] = {.19, .96, .78, 1};
    const char *font = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
    if (std::filesystem::exists(font))
        ui::GetIO().Fonts->AddFontFromFileTTF(font, 16);
}
const ImVec4 mint(.28, 1, .81, 1);
void panel(const char *id, float x, float y, float px = 0, float py = 0) {
    ui::SetNextWindowPos({x, y}, ImGuiCond_Always, {px, py});
    ui::Begin(id, nullptr,
              ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                  ImGuiWindowFlags_NoSavedSettings);
}
void hud(const Course &c, const Race &r, float best, bool pause) {
    auto [w, h] = ui::GetIO().DisplaySize;
    panel("time", 22, 22);
    ui::TextColored(mint, "R I D G E L I N E   /   %s", c.closed ? "CIRCUIT" : "SPRINT");
    ui::PushFont(nullptr, 29);
    ui::Text("%02d:%05.2f", int(r.time) / 60, std::fmod(r.time, 60.f));
    ui::PopFont();
    ui::ProgressBar(r.s / c.length(), {231, 5}, "");
    ui::Text("%.0f / %.0f m", r.s, c.length());
    if (best > 0)
        ui::TextColored(mint, "Best   %.2f s", best);
    ui::End();
    panel("speed", w - 22, h - 22, 1, 1);
    ui::PushFont(nullptr, 44);
    ui::Text("%03d", int(r.v * 3.6f));
    ui::PopFont();
    ui::SameLine();
    ui::TextColored(mint, "KM/H");
    ui::ProgressBar(r.v / 66, {152, 5}, "");
    ui::End();
    panel("keys", 22, h - 22, 0, 1);
    ui::TextColored(mint, "TAB  Workshop     C  Camera     R  Retry     P  Pause");
    if (r.state == State::Crashed && r.elapsed >= 1.35f)
        ui::TextColored({1, .38f, .18f, 1}, "GAME OVER    /    R  Restart");
    else if (!r.s)
        ui::TextUnformatted("W  Accelerate     A / D  Steer     S  Brake");
    ui::End();
    if (r.state == State::Finished || pause) {
        panel("result", w * .5f, h * .36f, .5f, .5f);
        ui::PushFont(nullptr, 30);
        ui::TextColored(mint, "%s", r.state == State::Finished ? "Finish" : "Paused");
        ui::PopFont();
        if (r.state == State::Finished)
            ui::Text("%.2f seconds     R  Race again", r.time);
        else
            ui::TextUnformatted("P  Resume");
        ui::End();
    }
}
struct Workshop {
    std::string code = demo, message;
    int selected = 0;
    float angle = .63f, zoom = 1;
    bool focus = false, scroll = false;
    void menu(const Course &c, bool &edit) {
        auto h = ui::GetIO().DisplaySize.y;
        ui::SetNextWindowPos({16, 16});
        ui::SetNextWindowSize({322, h - 32});
        ui::Begin("Workshop", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        ui::TextColored(mint, "R I D G E L I N E    /    WORKSHOP");
        ui::Text("%s   /   %.0f m   /   %zu of %d", c.closed ? "Circuit" : "Sprint", c.length(), code.size(),
                 limit);
        ui::SeparatorText("Course order");
        const std::string types = "SLROH";
        const char *names[] = {"Straight", "Left 90", "Right 90", "Loop", "Crest"};
        if (ui::BeginListBox("##pieces", {-1, std::max(78.f, h - 493)})) {
            for (int i = 0; i < int(code.size()); i++) {
                char label[60];
                snprintf(label, sizeof(label), "%02d    %s", i + 1, names[types.find(code[i])]);
                if (ui::Selectable(label, selected == i))
                    selected = i;
                if (selected == i && (scroll || ui::IsWindowAppearing()))
                    ui::SetScrollHereY();
            }
            ui::EndListBox();
            scroll = false;
        }
        ui::SeparatorText("Insert after selection");
        ui::BeginDisabled(code.size() >= limit);
        for (int i = 0; i < 5; i++) {
            if (i % 3)
                ui::SameLine();
            if (ui::Button(names[i], {88, 0})) {
                code.insert(++selected, 1, types[i]);
                message.clear();
                scroll = true;
            }
        }
        ui::EndDisabled();
        ui::SameLine();
        ui::BeginDisabled(code.size() == 1);
        if (ui::Button("Remove", {88, 0})) {
            code.erase(selected, 1);
            selected = std::max(0, selected - 1);
            message.clear();
            scroll = true;
        }
        ui::EndDisabled();
        ui::SeparatorText("Layout");
        if (ui::Button("New")) {
            code = "S";
            selected = 0;
            message.clear();
            scroll = true;
        }
        ui::SameLine();
        if (ui::Button("Demo")) {
            code = demo;
            selected = 0;
            message.clear();
            scroll = true;
        }
        ui::SameLine();
        if (ui::Button("Save")) {
            std::ofstream f(filename);
            f << code << '\n';
            f.close();
            message = f ? "Saved ridgeline.track" : "Cannot save track";
        }
        ui::SameLine();
        if (ui::Button("Load")) {
            std::ifstream f(filename);
            std::string input;
            if (std::getline(f, input) && valid(input)) {
                code = input;
                selected = 0;
                scroll = true;
                message = "Loaded ridgeline.track";
            } else
                message = "Missing or invalid track";
        }
        ui::TextColored(mint, "%s", message.c_str());
        ui::Checkbox("Focus selection", &focus);
        ui::SliderFloat("Orbit", &angle, 0, 2 * piF, "%.2f");
        ui::SliderFloat("Zoom", &zoom, .45f, 3, "%.2f");
        if (ui::Button("Drive   /   TAB", {-1, 39}))
            edit = false;
        ui::End();
    }
    void preview(const Course &c, Builder &b, vec3 &eye, vec3 &target, vec3 &up) {
        int first = selected ? c.ends[selected - 1] : 0, last = c.ends[selected];
        vec3 lo = c.path[0].p, hi = lo;
        if (focus)
            lo = hi = c.path[first].p;
        for (int i = 0; i < int(c.path.size()); i++) {
            if (i > first && i <= last) {
                Frame a = c.path[i - 1], d = c.path[i];
                b.quad(a.at(-5, .12), a.at(5, .12), d.at(5, .12), d.at(-5, .12), {.01, .78, .5}, 5);
            }
            if (!focus || (i >= first && i <= last)) {
                lo = min(lo, c.path[i].p);
                hi = max(hi, c.path[i].p);
            }
        }
        target = (lo + hi) * .5f;
        float radius = (length(hi - lo) + 36) / zoom;
        target -= vec3(cos(angle), 0, -sin(angle)) * (radius * .22f);
        eye = target + vec3(sin(angle) * .78f, .99f, cos(angle) * .78f) * radius;
        up = Y;
    }
};
int main(int argc, char **argv) try {
    if (argc > 1 && std::string(argv[1]) == "--test")
        return test();
    Renderer renderer(false);
    auto window = renderer.window;
    style();
    Workshop editor;
    Course c(editor.code);
    renderer.upload(world(c));
    Race race;
    float best = 0;
    bool edit = false, pause = false, hood = false;
    double prev = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        double now = glfwGetTime();
        float dt = std::min(.1f, float(now - prev));
        prev = now;
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        if (!w || !h) {
            glfwWaitEvents();
            continue;
        }
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ui::NewFrame();
        auto key = [](ImGuiKey k) { return ui::IsKeyPressed(k, false); };
        auto down = [](ImGuiKey a, ImGuiKey b) { return ui::IsKeyDown(a) || ui::IsKeyDown(b); };
        if (key(ImGuiKey_Escape))
            glfwSetWindowShouldClose(window, true);
        if (key(ImGuiKey_Tab)) {
            edit = !edit;
            race = {};
            pause = false;
        }
        if (edit) {
            auto before = editor.code;
            editor.menu(c, edit);
            if (before != editor.code) {
                c = Course(editor.code);
                renderer.upload(world(c));
                best = 0;
            }
        }
        Builder dynamic;
        vec3 eye, target, up;
        if (edit)
            editor.preview(c, dynamic, eye, target, up);
        else {
            if (key(ImGuiKey_R)) {
                race = {};
                pause = false;
            }
            if (key(ImGuiKey_P))
                pause = !pause;
            if (key(ImGuiKey_C))
                hood = !hood;
            float gas = down(ImGuiKey_W, ImGuiKey_UpArrow);
            float brake = down(ImGuiKey_S, ImGuiKey_DownArrow);
            float steer =
                int(down(ImGuiKey_D, ImGuiKey_RightArrow)) - int(down(ImGuiKey_A, ImGuiKey_LeftArrow));
            if (!pause) {
                while (dt > 0) {
                    float step = std::min(dt, 1.f / 120);
                    race.step(c, step, gas, brake, steer);
                    dt -= step;
                }
                if (race.state == State::Finished && (!best || race.time < best))
                    best = race.time;
            }
            Frame a = race.pose(c);
            if (race.state == State::Falling || race.state == State::Crashed) {
                up = Y;
                target = a.at(0, .65f);
                eye = target + race.cameraOffset;
                if (race.state == State::Crashed && !race.side)
                    eye = target + race.cameraOffset * (1 - .47f * smoothstep(0.f, 1.6f, race.elapsed));
            } else {
                up = a.up();
                eye = hood ? a.at(0, 1.37, .55) : a.at(0, 3.08, -7.36);
                target = a.at(0, hood ? 1.21f : 1.04f, 9);
            }
            vehicle(dynamic, a, race.s, brake && race.state == State::Driving);
            if (race.state == State::Crashed)
                crashEffects(dynamic, race);
            hud(c, race, best, pause);
        }
        mat4 projection = perspective(radians(edit ? 55.f : 61.f), float(w) / h, edit ? 1.f : .08f,
                                      edit ? 16000.f : 3400.f);
        projection[1][1] *= -1;
        ui::Render();
        renderer.draw({projection * lookAt(eye, target, up), vec4(eye, edit ? -1 : 1), vec4(target, 0)},
                      dynamic.mesh);
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
