#include "scenery.hpp"
#include "workshop.hpp"
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#include <filesystem>
#include <iostream>

namespace ui = ImGui;
int test() {
    Workshop editor;
    Layout loaded;
    if (!loaded.decode(editor.map.encode()) || loaded != editor.map || loaded.decode("RG1:") ||
        loaded.decode("S!"))
        return 1;
    if (!loaded.decode("SSSOSHRRSSSOSHRR") || !loaded.trace().closed)
        return 16;
    Course c(editor.map);
    if (!c.closed || c.spans.size() != 1)
        return 2;
    for (float s = 0; s < c.length(); s += .2f) {
        auto a = c.sample(s);
        if (!(length(a.up()) > .999f && distance(a.p, c.sample(s + .2f).p) < .201f))
            return 3;
    }
    Race slow;
    slow.s = c.path[c.ends[0]].s + 40 + 58;
    slow.v = 6;
    for (int i = 0; i < 120; i++)
        slow.step(c, 1.f / 120, 0, 0, 0);
    if (slow.state != State::Falling || slow.body.p.y > 35)
        return 4;
    for (int i = 0; i < 600; i++)
        slow.step(c, 1.f / 120, 1, 0, 1);
    if (slow.state != State::Crashed || slow.v != 0)
        return 5;
    Race straight;
    for (int i = 0; i < 1200; i++)
        straight.step(c, 1.f / 120, 1, 0, 0);
    if (straight.state != State::Falling && straight.state != State::Crashed)
        return 6;
    Race race;
    for (int i = 0; i < 12000 && race.state == State::Driving; i++) {
        float desired = c.sample(race.s + race.v * .1f).heading - .05f * race.x;
        race.step(c, 1.f / 120, 1, 0, clamp((desired - race.yaw) * 9.f, -1.f, 1.f));
    }
    if (race.state != State::Finished || race.time > 60)
        return 7;
    Race shortcut;
    shortcut.grass = true;
    shortcut.body = c.sample(c.length() - 8);
    shortcut.v = 20;
    for (int i = 0; i < 80; ++i)
        shortcut.step(c, 1.f / 120, 1, 0, 0);
    if (shortcut.state != State::Driving || shortcut.missedFinishUntil <= shortcut.time || shortcut.covered > 10)
        return 39;
    Layout straightMap;
    straightMap.put({8, 8}, {'A', 0});
    straightMap.put({8, 7}, {'S', 0});
    Course sprint(straightMap);
    Race detour;
    for (int i = 0; i < 360; ++i)
        detour.step(sprint, 1.f / 120, 1, 0, 0);
    Race repeat = detour;
    repeat.s = 0;
    for (int i = 0; i < 100; ++i)
        repeat.step(sprint, 1.f / 120, 1, 0, 0);
    if (repeat.covered != detour.covered)
        return 43;
    detour.grass = true;
    detour.body = sprint.sample(detour.s + 25);
    detour.body.p = detour.body.at(5.9f, turf);
    for (int i = 0; i < 1200 && detour.state == State::Driving; ++i)
        detour.step(sprint, 1.f / 120, 1, 0, 0);
    if (detour.state != State::Finished || abs(sprint.length() - detour.covered - 25) > 1)
        return 40;
    editor.map = {};
    Course empty(editor.map, true);
    if (empty.ground(Layout::center({15, 15})) != turf || world(empty).empty())
        return 37;
    for (float angle : {0.f, .82f, 3.14f}) {
        editor.orbit = angle;
        editor.tilt = angle == 0 ? 0.f : .75f;
        auto camera = editor.view(1280, 720);
        for (ivec2 cell : {ivec2(7, 6), ivec2(8, 8), ivec2(9, 7)}) {
            auto mouse = camera.screen(Layout::center(cell) + vec3(60, 0, -60));
            if (camera.pick(mouse) != cell)
                return 38;
        }
    }
    editor.paint({4, 9}, false);
    editor.paint({4, 6}, false);
    editor.paint({7, 6}, false);
    if (editor.map.trace().connected != 7 || !editor.map.get({4, 6}).corner())
        return 8;
    editor.restore(editor.undo, editor.redo);
    if (editor.map.start() != -1)
        return 9;
    editor.restore(editor.redo, editor.undo);
    Course bend(editor.map);
    Race driver;
    driver.v = 40;
    driver.yaw = .45f;
    for (int i = 0; i < 80; i++)
        driver.step(bend, 1.f / 120, 1, 0, 0);
    if (!driver.grass || driver.state != State::Driving || driver.x < 6)
        return 10;
    for (int i = 0; i < 160; i++)
        driver.step(bend, 1.f / 120, 1, 0, -1);
    for (int i = 0; i < 360 && driver.grass; i++)
        driver.step(bend, 1.f / 120, 1, 0, 0);
    if (driver.grass || driver.state != State::Driving || driver.yaw >= 0)
        return 11;
    Race noSteer;
    for (int i = 0; i < 1500 && !noSteer.grass; i++)
        noSteer.step(bend, 1.f / 120, 1, 0, 0);
    if (!noSteer.grass || noSteer.state != State::Driving || noSteer.s < tileSize * 3)
        return 17;
    Layout cross;
    cross.put({4, 5}, {'A', 0});
    cross.put({4, 4}, {'V', 0});
    cross.put({4, 3}, {'T', 0});
    Course overpass(cross);
    if (overpass.spans.size() != 2 || overpass.sample(204).p.y < 9)
        return 12;
    int span = 0;
    float s = 0, x = 0;
    if (!overpass.project(Layout::center({4, 4}), s, x, span) || span != 1)
        return 18;
    auto approach = [](const Course &course, float side, float speed) {
        Frame mid = course.sample((tileSize + course.length()) * .5f);
        Race r;
        r.grass = true;
        r.v = speed;
        r.body.p = mid.at(12 * side, 0);
        r.body.p.y = turf;
        r.body.f = normalize(glm::cross(Y, mid.f)) * side;
        r.body.r = glm::cross(r.body.f, Y);
        for (int i = 0; i < 120 && r.grass && r.v > 0 && r.state == State::Driving; ++i)
            r.step(course, 1.f / 120, 1, 0, 0);
        return r;
    };
    straightMap.put({8, 7}, {'B', 0});
    Course bank(straightMap);
    auto stopped = approach(bank, -1, 12);
    if (!stopped.grass || stopped.v != 0 || stopped.state != State::Driving ||
        approach(bank, -1, 40).state != State::Crashed || approach(bank, 1, 12).grass)
        return 41;
    straightMap.put({8, 7}, {'U', 0});
    Course bridge(straightMap);
    auto underneath = approach(bridge, 1, 40);
    if (underneath.state != State::Driving || underneath.body.p.x > -6)
        return 42;
    Race impact;
    impact.s = 300;
    impact.v = 38;
    impact.yaw = .5f;
    for (int i = 0; i < 80; i++)
        impact.step(overpass, 1.f / 120, 1, 0, 0);
    if (impact.state != State::Crashed)
        return 13;
    for (char k : roads) {
        if (k == 'A')
            continue;
        Layout l;
        l.put({8, 8}, {'A', 0});
        l.put({8, 7}, {k, 0});
        Course piece(l);
        if (l.trace().connected != 2 || piece.length() < 200)
            return 14;
        for (const auto &f : piece.path)
            if (!(length(f.up()) > .999f))
                return 15;
    }
    Layout terrain;
    terrain.put({8, 8}, {'A', 0});
    terrain.put({8, 7}, {'E', 0, 3});
    terrain.put({8, 7}, {'T', 0});
    if (terrain.get({8, 7}).height() != 36)
        return 19;
    terrain.put({8, 7}, {'E', 0, 4});
    if (!loaded.decode(terrain.encode()) || loaded != terrain || loaded.get({8, 7}).kind != 'T')
        return 20;
    Course bore(loaded);
    if (bore.ground(Layout::center({8, 7})) < 46 || bore.sample(204).p.y != 0)
        return 21;
    std::string previous = "RG1:";
    for (auto t : terrain.tiles) {
        previous += t.kind;
        previous += char('0' + t.dir);
    }
    if (!loaded.decode(previous) || loaded.get({8, 7}).height() != 24)
        return 22;
    terrain.put({8, 7}, {'Q', 0});
    terrain.put({9, 8}, {'W', 1});
    terrain.put({9, 7}, {'W', 3});
    Course roll(terrain);
    for (float offset : {-2.f, 0.f, 2.f}) {
        Race pass;
        pass.s = pass.covered = pass.furthest = tileSize;
        pass.v = 25;
        pass.x = offset;
        Race missed = pass;
        for (int i = 0; i < 1200 && missed.state == State::Driving; i++)
            missed.step(roll, 1.f / 120, 1, 0, 0);
        if (missed.state != State::Falling || missed.yaw != 0)
            return 36;
        for (int i = 0; i < 1200 && pass.state == State::Driving; i++) {
            float desired = roll.sample(pass.s + pass.v * .1f).heading - .05f * pass.x;
            pass.step(roll, 1.f / 120, 1, 0, clamp((desired - pass.yaw) * 9.f, -1.f, 1.f));
        }
        if (pass.state != State::Finished || pass.grass)
            return 23;
    }
    Race coast;
    coast.s = tileSize;
    coast.v = 25;
    for (int i = 0; i < 1200 && coast.state == State::Driving; i++)
        coast.step(roll, 1.f / 120, 0, 0, 0);
    if (coast.state != State::Falling)
        return 24;
    Builder lake;
    water(lake, roll.water);
    int joined = 0;
    for (auto &v : lake.mesh)
        if (v.p.z == -tileSize / 2 && abs(v.p.x - tileSize) < 60) {
            if (v.mat != 7 || v.color.x < 8 || roll.ground(v.p) >= v.p.y)
                return 25;
            ++joined;
        }
    if (!joined)
        return 26;
    Layout testMap;
    testMap.put({8, 9}, {'A', 0});
    testMap.put({8, 8}, {'D', 0});
    testMap.put({8, 7}, {'I', 0});
    testMap.put({9, 8}, {'W', 0});
    testMap.put({9, 7}, {'W', 0});
    testMap.put({7, 7}, {'Y', 3});
    testMap.put({8, 6}, {'Z', 0});
    Course testTrack(testMap);
    for (float z : {-100.f, -68.f, 0.f}) {
        if (testTrack.water.depth({7, 0, z}) > 0 || testTrack.water.depth({10, 0, z}) <= 0)
            return 27;
    }
    for (auto &[prop, kind] : testTrack.props)
        if (kind == 'Y' && (abs(prop.p.x) > 32 || abs(prop.p.x) < 16))
            return 28;
    Race asphalt, ice;
    asphalt.v = ice.v = 40;
    ice.s = tileSize * 2 + 4;
    for (int i = 0; i < 90; i++) {
        asphalt.step(testTrack, 1.f / 120, 1, 0, i < 35);
        ice.step(testTrack, 1.f / 120, 1, 0, i < 35);
        if (i == 34 && !(asphalt.slip > .02f && ice.slip > asphalt.slip * 2))
            return 29;
    }
    if (ice.slip < .15f || abs(asphalt.slip) > .01f)
        return 30;
    for (int i = 0; i < 420 && ice.state == State::Driving; i++)
        ice.step(testTrack, 1.f / 120, 1, 0, 0);
    if (ice.state != State::Splash || ice.body.p.y < -.1f)
        return 31;
    for (int i = 0; i < 420; i++)
        ice.step(testTrack, 1.f / 120, 1, 0, 1);
    if (ice.body.p.y > -2 || ice.state != State::Splash)
        return 32;
    TireTrails tracks;
    Race dirt;
    dirt.s = tileSize + 10;
    dirt.v = 20;
    dirt.x = 2;
    for (int i = 0; i < 120; i++) {
        dirt.step(testTrack, 1.f / 120, 0, 0, 0);
        tracks.record(testTrack, dirt);
    }
    if (tracks.tracks.size() < 40 || tracks.tracks.front().a.center.x < .9f)
        return 33;
    for (float x = -6; x <= 6; x += .25f)
        for (float speed : {12.f, 32.f}) {
            Race bypass;
            bypass.s = tileSize * 3;
            bypass.x = x;
            bypass.v = speed;
            for (int i = 0; i < 900 && bypass.state == State::Driving && bypass.v > 0; i++)
                bypass.step(testTrack, 1.f / 120, bypass.v < speed, 0, 0);
            if (speed < 20 ? bypass.state != State::Driving || bypass.v != 0 : bypass.state != State::Crashed)
                return 34;
        }
    Race weave;
    weave.s = weave.covered = weave.furthest = tileSize * 3;
    weave.v = 18;
    for (int i = 0; i < 1500 && weave.state == State::Driving; i++) {
        float phase = (weave.s - tileSize * 3) * piF / 27;
        float target = std::atan(-.39f * sin(phase)) - .11f * (weave.x - 3.4f * cos(phase));
        weave.step(testTrack, 1.f / 120, weave.v < 18, 0, clamp((target - weave.yaw) * 12, -1.f, 1.f));
    }
    if (weave.state != State::Finished)
        return 35;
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
    if (r.time < r.missedFinishUntil)
        ui::TextColored({1, .64f, .22f, 1}, "FINISH NOT COUNTED   /   Route skipped");
    else if (r.missedRoute(c))
        ui::TextColored({1, .64f, .22f, 1}, "MISSED ROUTE   /   Return to %.0f m", r.furthest);
    else if (r.grass || r.span)
        ui::TextColored(mint, "%s", r.grass ? "OFF ROAD" : "FREE DRIVE");
    else {
        ui::ProgressBar(r.s / c.length(), {231, 5}, "");
        ui::Text("%.0f / %.0f m", r.s, c.length());
    }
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
    if (r.state == State::Splash && r.elapsed > 2.6f)
        ui::TextColored(mint, "SUBMERGED    /    R  Restart");
    else if (r.state == State::Crashed && r.elapsed >= 1.35f)
        ui::TextColored({1, .38f, .18f, 1}, "GAME OVER    /    R  Restart");
    else if (r.state == State::Driving && !r.grass &&
             (c.sample(r.s).kind == 'Q' || c.sample(std::min(r.s + 65, c.spans[r.span].y)).kind == 'Q'))
        ui::TextColored(mint, "ROLL   /   90+ km/h   /   Steer right in, left out");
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
int main(int argc, char **argv) try {
    if (argc > 1 && std::string(argv[1]) == "--test")
        return test();
    Renderer renderer(false);
    auto window = renderer.window;
    style();
    Workshop editor;
    Layout active = editor.map;
    Course c(active);
    renderer.upload(world(c));
    Race race;
    Dust dust;
    TireTrails trails;
    Meadow meadow;
    float best = 0;
    bool edit = false, workshopScene = false, pause = false, hood = false;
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
            if (!edit || editor.map.start() >= 0)
                edit = !edit;
            else
                editor.message = "Place a start before driving";
            editor.previous = ivec2(-1);
            race = {};
            dust = {};
            trails = {};
            pause = false;
        }
        if (edit)
            editor.menu(edit, c);
        if (editor.map != active || workshopScene != edit) {
            if (editor.map != active)
                best = 0;
            active = editor.map;
            workshopScene = edit;
            c = Course(active, edit);
            meadow = {};
            renderer.upload(world(c));
        }
        Builder dynamic;
        Mesh particles;
        vec3 eye, target;
        mat4 vp;
        if (edit) {
            auto size = ui::GetIO().DisplaySize;
            auto camera = editor.view(size.x, size.y);
            eye = camera.eye;
            target = editor.focus;
            vp = camera.vp;
        } else {
            vec3 up;
            if (key(ImGuiKey_R)) {
                race = {};
                dust = {};
                trails = {};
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
                    trails.record(c, race);
                    dt -= step;
                }
                if (race.state == State::Finished && (!best || race.time < best))
                    best = race.time;
            }
            Frame a = race.pose(c);
            if (race.state == State::Splash) {
                up = Y;
                target = a.p;
                target.y = .5f;
                eye = target + race.cameraOffset;
            } else if (race.state == State::Falling || race.state == State::Crashed) {
                up = Y;
                target = a.at(0, .65f);
                eye = target + race.cameraOffset;
                if (race.state == State::Crashed && !race.side)
                    eye = target + race.cameraOffset * (1 - .47f * smoothstep(0.f, 1.6f, race.elapsed));
            } else {
                up = a.up();
                Frame chase = a.turned(-.78f * race.slip);
                eye = hood ? a.at(0, 1.37, .55) : chase.at(0, 3.08, -7.36);
                target = hood ? a.at(0, 1.21f, 9) : chase.at(0, 1.04f, 9);
            }
            vehicle(dynamic, a, race.travel, brake && race.state == State::Driving);
            if (!pause) {
                bool dirt = race.state == State::Driving && !race.grass && a.kind == 'D' && race.v > 3;
                dust.update(std::min(.1f, ui::GetIO().DeltaTime), a, dirt ? race.v : 0);
            }
            particles = dust.draw(eye, target, up);
            if (race.state == State::Crashed)
                crashEffects(dynamic, race);
            if (race.state == State::Splash)
                spray(particles, race, eye, target);
            trails.draw(dynamic, eye);
            meadow.draw(dynamic, c, eye);
            hud(c, race, best, pause);
            mat4 projection = perspective(radians(61.f), float(w) / h, .28f, 5400.f);
            projection[1][1] *= -1;
            vp = projection * lookAt(eye, target, up);
        }
        ui::Render();
        vec4 splash = race.state == State::Splash
                          ? vec4(race.impact.p.x, race.impact.p.z, race.elapsed, race.side)
                          : vec4(0);
        renderer.draw({vp, vec4(eye, edit ? -1 : 1), vec4(target, 0),
                       vec4(float(now), visibleReflection(c, vp) ? 1 : 0, 0, 0), splash},
                      dynamic.mesh, true, particles);
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
