#pragma once
#include "course.hpp"
#include <imgui.h>
#include <fstream>

struct Workshop {
    Layout map = Layout::demo();
    std::vector<Layout> undo, redo;
    std::string message;
    Tile brush{'*', 0};
    glm::ivec2 previous{-1};
    int incoming = -1;
    static constexpr float sidebar = 332;
    glm::vec3 focus{-tileSize / 2, 0, -tileSize / 2};
    float orbit = 0, tilt = .38f, zoom = 7.5f;
    bool grid = true;

    struct View {
        glm::vec3 eye;
        glm::mat4 vp, inverse;
        glm::vec2 size;
        glm::vec3 ground(ImVec2 mouse) const {
            glm::vec2 ndc = glm::vec2(mouse.x, mouse.y) * 2.f / size - 1.f;
            glm::vec4 point = inverse * glm::vec4(ndc, .5f, 1);
            glm::vec3 ray = glm::vec3(point) - eye * point.w;
            return eye - ray * (eye.y / ray.y);
        }
        glm::ivec2 pick(ImVec2 mouse) const {
            auto p = ground(mouse);
            return glm::ivec2(glm::floor(glm::vec2(p.x, p.z) / tileSize + .5f)) + gridSize / 2;
        }
        ImVec2 screen(glm::vec3 p) const {
            glm::vec4 clip = vp * glm::vec4(p, 1);
            auto xy = (glm::vec2(clip) / std::max(1.f, clip.w) + 1.f) * size * .5f;
            return {xy.x, xy.y};
        }
    };
    View view(float w, float h) const {
        glm::vec3 back(std::sin(orbit), 0, std::cos(orbit)), vertical(0, 1, 0);
        auto eye = focus + (back * std::sin(tilt) + vertical * std::cos(tilt)) * (zoom * tileSize);
        auto up = vertical * std::sin(tilt) - back * std::cos(tilt);
        auto projection = glm::perspective(glm::radians(55.f), w / h, 5.f, 16000.f);
        projection[1][1] *= -1;
        projection[2][0] = -sidebar / w;
        auto vp = projection * glm::lookAt(eye, focus, up);
        return {eye, vp, glm::inverse(vp), {w, h}};
    }
    void checkpoint() {
        if (undo.size() == 80)
            undo.erase(undo.begin());
        undo.push_back(map);
        redo.clear();
        message.clear();
    }
    void restore(std::vector<Layout> &from, std::vector<Layout> &to) {
        if (from.empty())
            return;
        to.push_back(map);
        map = from.back();
        from.pop_back();
        message.clear();
    }
    void paint(glm::ivec2 p, bool erase) {
        if (!Layout::inside(p) || p == previous)
            return;
        if (!Layout::inside(previous)) {
            checkpoint();
            incoming = -1;
        }
        if (erase || brush.kind != '*') {
            Tile stamp = erase ? Tile{} : brush;
            if (stamp.kind != 'T' && stamp.kind != 'E')
                stamp.elevation = 2;
            if (Layout::inside(previous) && stamp.kind != 'A') {
                auto delta = p - previous;
                int steps = std::max(std::abs(delta.x), std::abs(delta.y));
                for (int i = 1; i < steps; i++)
                    map.put(previous + glm::ivec2(glm::round(glm::vec2(delta) * (float(i) / steps))), stamp);
            }
            map.put(p, stamp);
        } else if (!Layout::inside(previous)) {
            if (!map.get(p).road())
                map.put(p, {map.start() < 0 ? 'A' : 'S', brush.dir});
        } else {
            // Fill skipped cells even when a fast drag crosses several squares per frame.
            while (previous != p) {
                auto d = p - previous;
                int out = std::abs(d.x) > std::abs(d.y) ? (d.x > 0 ? 1 : 3) : (d.y > 0 ? 2 : 0);
                Tile old = map.get(previous);
                if (old.kind == 'A')
                    map.put(previous, {'A', out});
                else if (old.kind == 'S' || old.corner()) {
                    Tile t{'S', out};
                    if (incoming >= 0 && (out + 4 - incoming) % 2)
                        t = {'C', out == (incoming + 1) % 4 ? incoming : (incoming + 1) % 4};
                    map.put(previous, t);
                }
                previous += directions[out];
                if (!map.get(previous).road())
                    map.put(previous, {'S', out});
                incoming = out;
            }
        }
        previous = p;
    }
    struct Tool {
        char code;
        const char *label;
    };
    static constexpr Tool tools[] = {
        {'*', "Draw"},      {'.', "Erase"},    {'A', "Start"},  {'S', "Straight"},
        {'C', "Corner"},    {'B', "Bank"},     {'X', "Cross"},  {'D', "Dirt"},
        {'I', "Ice"},       {'K', "S-bend"},   {'H', "Crest"},  {'U', "Bridge"},
        {'O', "Loop"},      {'J', "Jump"},     {'Q', "Roll"},   {'P', "Pipe"},
        {'T', "Tunnel"},    {'V', "Flyover"},  {'Z', "Slalom"}, {'W', "Water"},
        {'F', "Forest"},    {'G', "Stands"},   {'Y', "Garage"}, {'M', "Turbine"},
        {'d', "Dirt turn"}, {'i', "Ice turn"}, {'E', "Hill"}};

    void canvas(float w, float h, const Course &scene) {
        namespace ui = ImGui;
        auto &io = ui::GetIO();
        auto mouse = io.MousePos;
        bool over = ui::IsMousePosValid() && mouse.x >= sidebar && mouse.x < w && mouse.y >= 0 && mouse.y < h;
        bool moving = ui::IsMouseDown(2) && io.MouseClickedPos[2].x >= sidebar;
        if (moving && io.KeyShift) {
            orbit -= io.MouseDelta.x * .008f;
            tilt = glm::clamp(tilt + io.MouseDelta.y * .006f, 0.f, .95f);
        } else if (over && (moving || io.MouseWheel != 0)) {
            auto anchor = view(w, h).ground({mouse.x - (moving ? io.MouseDelta.x : 0),
                                            mouse.y - (moving ? io.MouseDelta.y : 0)});
            zoom = glm::clamp(zoom * std::pow(.82f, io.MouseWheel), .7f, 36.f);
            focus += anchor - view(w, h).ground(mouse);
            focus = glm::clamp(focus, Layout::center({0, 0}), Layout::center({gridSize - 1, gridSize - 1}));
        }
        auto camera = view(w, h);
        auto cell = over && !moving ? camera.pick(mouse) : glm::ivec2(-1);
        bool erase = ui::IsMouseDown(1);
        bool remove = erase || brush.kind == '.';
        auto source = cell;
        // A garage or tree may be drawn on the verge of the neighboring road.
        if (remove && Layout::inside(cell) && !Layout::inside(previous)) {
            auto hit = camera.ground(mouse);
            for (auto &object : scene.vergeObjects)
                if (glm::distance(object.position, hit) < object.radius) {
                    source = object.cell;
                    break;
                }
        }
        if (!erase && !ui::IsMouseDown(0))
            previous = glm::ivec2(-1);
        else if (io.MouseClickedPos[erase ? 1 : 0].x >= sidebar && Layout::inside(cell)) {
            paint(source, erase);
            previous = cell;
        }

        auto draw = ui::GetBackgroundDrawList();
        draw->PushClipRect({sidebar, 0}, {w, h});
        auto point = [&](glm::ivec2 tile, float x, float z) {
            return camera.screen(Layout::center(tile) + glm::vec3(x, 0, z) * tileSize);
        };
        auto outline = [&](glm::ivec2 tile, ImU32 color, float line, float inset) {
            float r = .5f - inset;
            draw->AddQuad(point(tile, -r, -r), point(tile, r, -r), point(tile, r, r), point(tile, -r, r),
                          color, line);
        };
        if (grid) {
            for (int i = 0; i < gridSize * gridSize; ++i)
                outline(Layout::cell(i), IM_COL32(10, 32, 39, 60), 1, 0);
            auto route = map.trace();
            for (int i = 0; i < route.connected; i++)
                outline(route.legs[i].cell, IM_COL32(75, 255, 207, 138), 1.5f, .012f);
        }
        auto arrow = [&](glm::ivec2 tile, int dir, ImU32 ink) {
            auto f = directions[dir];
            auto at = [&](float x, float y) { return point(tile, f.x * y - f.y * x, f.y * y + f.x * x); };
            draw->AddTriangleFilled(at(-.082f, .18f), at(.082f, .18f), at(0, .38f), ink);
        };
        int start = map.start();
        if (start >= 0)
            arrow(Layout::cell(start), map.tiles[start].dir, IM_COL32(255, 174, 39, 255));
        if (Layout::inside(source)) {
            ImU32 ink = remove ? IM_COL32(255, 104, 79, 255) : IM_COL32(95, 255, 221, 255);
            outline(source, ink, 3, 0);
            if (!remove && (brush.road() || (brush.kind == '*' && !map.get(cell).road()))) {
                arrow(cell, brush.corner() ? (brush.dir + 1) % 4 : brush.dir, ink);
                if (brush.corner())
                    arrow(cell, (brush.dir + 2) % 4, ink);
            }
            auto tile = map.get(source);
            const char *name = "Grass";
            for (auto tool : tools)
                if (tile.kind != '.' && tool.code == tile.kind)
                    name = tool.label;
            if (!ui::IsMouseDown(0) && !erase)
                ui::SetTooltip("%s   /   %d, %d", name, source.x + 1, source.y + 1);
        }
        draw->PopClipRect();
    }
    void menu(bool &edit, const Course &scene) {
        namespace ui = ImGui;
        auto [w, h] = ui::GetIO().DisplaySize;
        if (ui::GetIO().KeyCtrl && ui::IsKeyPressed(ImGuiKey_Z))
            restore(undo, redo);
        if (ui::GetIO().KeyCtrl && ui::IsKeyPressed(ImGuiKey_Y))
            restore(redo, undo);
        ui::SetNextWindowPos({0, 0});
        ui::SetNextWindowSize({sidebar, h});
        ui::Begin("Workshop", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        const ImVec4 accent(.26f, .95f, .78f, 1);
        ui::TextColored(accent, "R I D G E L I N E   /   MAP LAB");
        Route route = map.trace();
        ui::Text("%s   /   %d connected   /   %d total", route.closed ? "Circuit" : "Sprint", route.connected,
                 int(route.legs.size()));
        ui::BeginDisabled(!route.connected);
        if (ui::Button("Drive   /   TAB", {143, 32}))
            edit = false;
        ui::EndDisabled();
        ui::SameLine();
        bool fit = ui::Button("Fit map   /   F", {143, 32}) || ui::IsKeyPressed(ImGuiKey_F);
        ui::SeparatorText("Brush");
        for (int i = 0; i < int(std::size(tools)); ++i) {
            auto [code, name] = tools[i];
            if (i % 3)
                ui::SameLine();
            bool active = brush.kind == code;
            if (active)
                ui::PushStyleColor(ImGuiCol_Button, ImVec4(.035f, .47f, .41f, 1));
            if (ui::Button(name, {92, 26}))
                brush.kind = code;
            if (active)
                ui::PopStyleColor();
        }
        const char *names[] = {"North", "East", "South", "West"};
        if (ui::Button("Rotate   R") || ui::IsKeyPressed(ImGuiKey_R, false))
            brush.dir = (brush.dir + 1) % 4;
        ui::SameLine();
        ui::TextColored(accent, "%s", names[brush.dir]);
        ui::SameLine();
        ui::Checkbox("Grid", &grid);
        if (brush.kind == 'E' || brush.kind == 'T') {
            ui::SetNextItemWidth(165);
            ui::SliderInt("Elevation", &brush.elevation, 1, 4, "%d", ImGuiSliderFlags_AlwaysClamp);
            ui::TextColored(accent, "%d m   /   Hill over tunnel keeps road", int(brush.height()));
        }
        ui::SeparatorText("Layout");
        if (ui::Button("Undo"))
            restore(undo, redo);
        ui::SameLine();
        if (ui::Button("Redo"))
            restore(redo, undo);
        ui::SameLine();
        if (ui::Button("New")) {
            checkpoint();
            map = {};
            brush = {'*', 0};
            fit = true;
        }
        ui::SameLine();
        if (ui::Button("Demo")) {
            checkpoint();
            map = Layout::demo();
            focus = {-tileSize / 2, 0, -tileSize / 2};
            orbit = 0;
            tilt = .38f;
            zoom = 7.5f;
        }
        if (ui::Button("Save", {143, 29})) {
            std::ofstream file("ridgeline.track");
            file << map.encode() << '\n';
            file.close();
            message = file ? "Saved ridgeline.track" : "Cannot save map";
        }
        ui::SameLine();
        if (ui::Button("Load", {143, 29})) {
            std::ifstream file("ridgeline.track");
            std::string text;
            Layout loaded;
            if (std::getline(file, text) && loaded.decode(text)) {
                checkpoint();
                map = loaded;
                message = "Loaded ridgeline.track";
                fit = true;
            } else
                message = "Missing or incompatible map";
        }
        if (fit) {
            focus = {-tileSize / 2, 0, -tileSize / 2};
            orbit = tilt = 0;
            zoom = (gridSize + 1.f) * std::max(1.f, h / std::max(w - sidebar, 1.f));
        }
        ui::TextWrapped("Drag to paint. Right-drag erases.\nWheel zooms. Middle-drag pans.\nShift + middle-drag orbits.");
        if (!route.connected)
            ui::TextColored(accent, "Draw a road or place a start.");
        if (!message.empty())
            ui::TextColored(accent, "%s", message.c_str());
        ui::End();
        if (edit)
            canvas(w, h, scene);
    }
};
