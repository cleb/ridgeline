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
    bool terrainLayer = false;
    int height = 12, radius = 3;
    glm::ivec2 lastNode{-1};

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
        glm::vec3 surface(ImVec2 mouse, const Course &scene) const {
            auto base = ground(mouse);
            auto ray = (eye - base) / eye.y;
            float y = std::min(eye.y, 115.f);
            while (y > Terrain::bottom - 1 && y > scene.ground(base + ray * y))
                y -= 1.f;
            return base + ray * y;
        }
        glm::ivec2 pick(ImVec2 mouse, const Course &scene) const {
            auto p = scene.sculpted ? surface(mouse, scene) : ground(mouse);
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
        previous = lastNode = glm::ivec2(-1);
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
            if (stamp.kind != 'T' && stamp.kind != 'E' && !raised(stamp.kind) && !jumpRamp(stamp.kind))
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
        {'O', "Loop"},      {'J', "Takeoff"},  {'Q', "Roll"},   {'P', "Pipe"},
        {'T', "Tunnel"},    {'V', "Flyover"},  {'Z', "Slalom"}, {'W', "Water"},
        {'F', "Forest"},    {'G', "Stands"},   {'Y', "Garage"}, {'M', "Turbine"},
        {'d', "Dirt turn"}, {'i', "Ice turn"}, {'E', "Hill"},
        {'R', "Raised"},    {'r', "High turn"}, {'L', "Ramp"},  {'j', "Landing"}};

    void sculpt(glm::ivec2 node, bool erase) {
        if (!Terrain::inside(node) || node == lastNode)
            return;
        if (!Terrain::inside(lastNode)) {
            checkpoint();
            lastNode = node;
        }
        int target = erase ? 0 : height;
        glm::ivec2 delta = node - lastNode;
        int count = std::max({1, abs(delta.x), abs(delta.y)});
        for (int i = 1; i <= count; ++i) {
            auto center = lastNode + glm::ivec2(glm::round(glm::vec2(delta) * (float(i) / count)));
            for (int z = -radius; z <= radius; ++z)
                for (int x = -radius; x <= radius; ++x) {
                    auto p = center + glm::ivec2(x, z);
                    float weight = 1 - glm::smoothstep(0.f, float(radius), glm::length(glm::vec2(x, z)));
                    int original = undo.back().terrain.get(p);
                    int value = int(std::round(glm::mix(float(original), float(target), weight)));
                    if (abs(value - target) < abs(map.terrain.get(p) - target))
                        map.terrain.set(p, value);
                }
        }
        lastNode = node;
    }

    void terrainCanvas(const Course &scene, const View &camera, bool over) {
        namespace ui = ImGui;
        auto &io = ui::GetIO();
        bool erase = ui::IsMouseDown(1);
        bool painting = erase || ui::IsMouseDown(0);
        if (!painting)
            lastNode = glm::ivec2(-1);
        if (!over)
            return;
        auto node = Terrain::node(camera.surface(io.MousePos, scene));
        if (!Terrain::inside(node))
            return;
        if (painting && io.MouseClickedPos[erase ? 1 : 0].x >= sidebar &&
            (!Terrain::inside(lastNode) || io.MouseDelta.x || io.MouseDelta.y))
            sculpt(node, erase);
        auto draw = ui::GetBackgroundDrawList();
        draw->PushClipRect({sidebar, 0}, {camera.size.x, camera.size.y});
        auto point = [&](glm::ivec2 p) {
            auto v = Terrain::point(p);
            v.y = scene.ground(v);
            return camera.screen(v);
        };
        int extent = radius + 4;
        for (int z = -extent; z <= extent; ++z)
            for (int x = -extent; x <= extent; ++x) {
                auto p = node + glm::ivec2(x, z);
                if (!Terrain::inside(p))
                    continue;
                auto pos = point(p);
                if (grid)
                    for (int d : {1, 2})
                        if (Terrain::inside(p + directions[d]))
                            draw->AddLine(pos, point(p + directions[d]), IM_COL32(15, 37, 42, 100));
                if (x * x + z * z < radius * radius)
                    draw->AddCircleFilled(pos, p == node ? 5 : 2.5f,
                                          erase ? IM_COL32(255, 112, 83, 255) : IM_COL32(80, 255, 204, 255));
            }
        draw->PopClipRect();
        ui::SetTooltip("Terrain   /   %d m  ->  %d m", map.terrain.get(node), erase ? 0 : height);
    }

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
        if (terrainLayer)
            return terrainCanvas(scene, camera, over && !moving);
        auto cell = over && !moving ? camera.pick(mouse, scene) : glm::ivec2(-1);
        bool erase = ui::IsMouseDown(1);
        bool remove = erase || brush.kind == '.';
        auto source = cell;
        // A garage or tree may be drawn on the verge of the neighboring road.
        if (remove && Layout::inside(cell) && !Layout::inside(previous)) {
            auto hit = camera.surface(mouse, scene);
            hit.y = 0;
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
            auto p = Layout::center(tile) + glm::vec3(x, 0, z) * tileSize;
            if (scene.sculpted)
                p.y = scene.ground(p);
            return camera.screen(p);
        };
        auto outline = [&](glm::ivec2 tile, ImU32 color, float line, float inset) {
            float r = .5f - inset;
            int steps = scene.sculpted ? Terrain::subdivisions : 1;
            for (int side = 0; side < 4; ++side)
                for (int i = 0; i < steps; ++i) {
                    auto p = glm::vec2(directions[side]) * r +
                             glm::vec2(directions[(side + 1) % 4]) * (r * (2.f * i / steps - 1));
                    draw->PathLineTo(point(tile, p.x, p.y));
                }
            draw->PathStroke(color, ImDrawFlags_Closed, line);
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
            const char *name = legacyDeck(tile.kind) ? "Auto deck" : tile.kind == 'g' ? "Jump" : "Grass";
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
        ui::SetNextWindowBgAlpha(.97f);
        ui::Begin("Workshop", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        const ImVec4 accent(.26f, .95f, .78f, 1);
        ui::PushFont(nullptr, 20);
        ui::TextColored(accent, "RIDGELINE    /    MAP LAB");
        ui::PopFont();
        Route route = map.trace();
        ui::Text("%s   /   %d connected   /   %d total", route.closed ? "Circuit" : "Sprint", route.connected,
                 int(route.legs.size()));
        ui::BeginDisabled(!route.connected);
        ui::PushStyleColor(ImGuiCol_Button, ImVec4(.02f, .42f, .36f, 1));
        if (ui::Button("Drive   /   TAB", {143, 32}))
            edit = false;
        ui::PopStyleColor();
        ui::EndDisabled();
        ui::SameLine();
        bool fit = ui::Button("Fit map   /   F", {143, 32}) || ui::IsKeyPressed(ImGuiKey_F);
        if (ui::RadioButton("Track", !terrainLayer))
            terrainLayer = false;
        ui::SameLine();
        if (ui::RadioButton("Terrain", terrainLayer))
            terrainLayer = true;
        ui::SameLine();
        ui::Checkbox("Grid", &grid);
        if (terrainLayer) {
            ui::SeparatorText("Terrain   /   17 m spacing");
            ui::SliderInt("Height", &height, Terrain::bottom, Terrain::top, "%d m",
                          ImGuiSliderFlags_AlwaysClamp);
            ui::SliderInt("Radius", &radius, 1, 8, "%d", ImGuiSliderFlags_AlwaysClamp);
            ui::TextWrapped("Drag to set height. Right-drag restores level ground. Use radius 1 for a "
                            "single point. Ordinary roads follow the terrain.");
        } else {
            brushes();
        }
        ui::SeparatorText("Layout");
        layoutControls(fit);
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
    void brushes() {
        namespace ui = ImGui;
        const ImVec4 accent(.26f, .95f, .78f, 1);
        for (int i = 0; i < int(std::size(tools)); ++i) {
            auto [code, name] = tools[i];
            if (i % 3)
                ui::SameLine();
            bool active = brush.kind == code;
            if (active)
                ui::PushStyleColor(ImGuiCol_Button, ImVec4(.035f, .47f, .41f, 1));
            if (ui::Button(name, {92, 24}))
                brush.kind = code;
            ImU32 stripe = IM_COL32(112, 149, 169, 255);
            if (code == 'D' || code == 'd' || code == 'E')
                stripe = IM_COL32(213, 148, 90, 255);
            else if (code == 'I' || code == 'i' || code == 'W')
                stripe = IM_COL32(109, 202, 255, 255);
            else if (code == 'F')
                stripe = IM_COL32(116, 195, 97, 255);
            else if (std::string_view("OHUQJjPVZ").find(code) != std::string_view::npos)
                stripe = IM_COL32(255, 130, 60, 255);
            auto p = ui::GetItemRectMin();
            ui::GetWindowDrawList()->AddRectFilled({p.x + 2, p.y + 5}, {p.x + 5, p.y + 19},
                                                   active ? IM_COL32_WHITE : stripe, 1);
            if (active)
                ui::PopStyleColor();
        }
        const char *names[] = {"North", "East", "South", "West"};
        if (ui::Button("Rotate   R") || ui::IsKeyPressed(ImGuiKey_R, false))
            brush.dir = (brush.dir + 1) % 4;
        ui::SameLine();
        ui::TextColored(accent, "%s", names[brush.dir]);
        if (brush.kind == 'E' || brush.kind == 'T' || raised(brush.kind) || jumpRamp(brush.kind)) {
            ui::SetNextItemWidth(165);
            ui::SliderInt("Elevation", &brush.elevation, 1, 4, "%d", ImGuiSliderFlags_AlwaysClamp);
            const char *tip = brush.kind == 'L' ? "Arrow points uphill"
                              : jumpRamp(brush.kind) ? "Arrow points along travel"
                              : raised(brush.kind) ? "Level deck + guardrails"
                                                   : "Hill over tunnel keeps road";
            ui::TextColored(accent, "%d m   /   %s", int(brush.height()), tip);
        }
    }
    void layoutControls(bool &fit) {
        namespace ui = ImGui;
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
    }
};
