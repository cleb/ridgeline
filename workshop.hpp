#pragma once
#include "layout.hpp"
#include <imgui.h>
#include <fstream>

struct Workshop {
    Layout map = Layout::demo();
    std::vector<Layout> undo, redo;
    std::string message;
    Tile brush{'*', 0};
    glm::ivec2 previous{-1}, focus{7, 7};
    int incoming = -1;
    bool preview = false;
    float orbit = .64f, zoom = 3;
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
        previous = focus = p;
    }
    void icon(ImDrawList *draw, ImVec2 center, float size, Tile t, bool connected) {
        if (t.kind == '.')
            return;
        auto f = directions[t.dir];
        auto point = [&](float x, float y) {
            return ImVec2(center.x + size * (f.x * y - f.y * x), center.y + size * (f.y * y + f.x * x));
        };
        ImU32 ink = connected ? IM_COL32(87, 237, 194, 255) : IM_COL32(190, 204, 212, 255);
        ImU32 dark = IM_COL32(17, 36, 49, 255);
        if (t.kind == 'D' || t.kind == 'd')
            ink = IM_COL32(211, 141, 83, 255);
        if (t.kind == 'I' || t.kind == 'i')
            ink = IM_COL32(141, 210, 255, 255);
        if (t.kind == 'A')
            ink = IM_COL32(255, 181, 58, 255);
        if (t.kind == 'W' || t.kind == 'F') {
            draw->AddRectFilled({center.x - size * .45f, center.y - size * .45f},
                                {center.x + size * .45f, center.y + size * .45f},
                                t.kind == 'W' ? IM_COL32(34, 115, 173, 255) : IM_COL32(45, 127, 78, 255), 3);
            if (t.kind == 'F')
                draw->AddTriangleFilled(point(-.31f, -.25f), point(.31f, -.25f), point(0, .33f), ink);
            else
                for (float y : {-.13f, .13f})
                    draw->AddLine(point(-.27f, y), point(.27f, y), ink, size * .07f);
            return;
        }
        if (t.kind == 'E') {
            for (int i = 0; i < t.elevation; i++)
                draw->AddCircle(center, (.4f - i * .09f) * size, IM_COL32(149, 205, 102, 255), 20,
                                size * .04f);
            return;
        }
        if (t.corner()) {
            draw->PathLineTo(point(0, -.5f));
            draw->PathBezierCubicCurveTo(point(0, -.224f), point(.224f, 0), point(.5f, 0));
            draw->PathStroke(ink, 0, size * .32f);
            if (t.kind == 'B')
                draw->AddCircleFilled(point(.16f, -.16f), size * .08f, dark);
            return;
        }
        if (t.crossing())
            draw->AddLine(point(-.5, 0), point(.5, 0), ink, size * .32f);
        if (t.road()) {
            if (t.kind == 'V')
                draw->AddLine(point(0, -.47), point(0, .47), dark, size * .52f);
            draw->AddLine(point(0, -.5), point(0, .5), ink, size * .32f);
        }
        if (t.kind == 'A')
            draw->AddTriangleFilled(point(-.32f, -.17f), point(.32f, -.17f), point(0, .36f), ink);
        else if (t.kind == 'O')
            draw->AddCircle(center, size * .32f, ink, 24, size * .09f);
        else if (t.kind != 'S' && !t.crossing()) {
            const char symbol[] = {t.kind, 0};
            float height = std::min(size * .58f, 20.f);
            draw->AddCircleFilled(center, size * .31f, dark);
            draw->AddText(ImGui::GetFont(), height, {center.x - height * .36f, center.y - height * .5f}, ink,
                          symbol);
        }
    }
    void menu(bool &edit) {
        namespace ui = ImGui;
        auto [w, h] = ui::GetIO().DisplaySize;
        if (ui::IsKeyPressed(ImGuiKey_R, false) ||
            (ui::GetIO().MousePos.x > 332 && ui::GetIO().MouseWheel != 0))
            brush.dir = (brush.dir + (ui::GetIO().MouseWheel < 0 ? 3 : 1)) % 4;
        if (!preview && ui::GetIO().KeyCtrl && ui::IsKeyPressed(ImGuiKey_Z))
            restore(undo, redo);
        if (!preview && ui::GetIO().KeyCtrl && ui::IsKeyPressed(ImGuiKey_Y))
            restore(redo, undo);
        if (!ui::IsMouseDown(0) && !ui::IsMouseDown(1))
            previous = glm::ivec2(-1);
        auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove;
        ui::SetNextWindowPos({0, 0});
        ui::SetNextWindowSize({332, h});
        ui::Begin("Workshop", nullptr, flags);
        const ImVec4 accent(.26f, .95f, .78f, 1);
        ui::TextColored(accent, "R I D G E L I N E   /   MAP LAB");
        Route route = map.trace();
        ui::Text("%s   /   %d connected   /   %d total", route.closed ? "Circuit" : "Sprint", route.connected,
                 int(route.legs.size()));
        ui::BeginDisabled(!route.connected);
        if (ui::Button("Drive   /   TAB", {143, 34}))
            edit = false;
        ui::SameLine();
        if (ui::Button(preview ? "Back to grid" : "3D preview", {143, 34}))
            preview = !preview;
        ui::EndDisabled();
        if (preview) {
            ui::SeparatorText("Camera");
            ui::SliderFloat("Orbit", &orbit, 0, 6.283f);
            ui::SliderFloat("Range", &zoom, .5f, 18.f);
            ui::TextWrapped("Centered on the last selected tile. Middle-click a different tile in the grid "
                            "to inspect it.");
        } else {
            struct Tool {
                char code;
                const char *label;
            };
            const Tool tools[] = {{'*', "Draw"},      {'.', "Erase"},    {'A', "Start"},  {'S', "Straight"},
                                  {'C', "Corner"},    {'B', "Bank"},     {'X', "Cross"},  {'D', "Dirt"},
                                  {'I', "Ice"},       {'K', "S-bend"},   {'H', "Crest"},  {'U', "Bridge"},
                                  {'O', "Loop"},      {'J', "Jump"},     {'Q', "Roll"},   {'P', "Pipe"},
                                  {'T', "Tunnel"},    {'V', "Flyover"},  {'Z', "Slalom"}, {'W', "Water"},
                                  {'F', "Forest"},    {'G', "Stands"},   {'Y', "Garage"}, {'M', "Turbine"},
                                  {'d', "Dirt turn"}, {'i', "Ice turn"}, {'E', "Hill"}};
            ui::SeparatorText("Brush");
            for (int i = 0; i < int(std::size(tools)); ++i) {
                auto [code, name] = tools[i];
                if (i % 3)
                    ui::SameLine();
                bool active = brush.kind == code;
                if (active)
                    ui::PushStyleColor(ImGuiCol_Button, ImVec4(.035f, .47f, .41f, 1));
                if (ui::Button(name, {92, 29}))
                    brush.kind = code;
                if (active)
                    ui::PopStyleColor();
                if (ui::IsItemHovered() && code != '*' && code != '.') {
                    ui::BeginTooltip();
                    ui::Dummy({60, 60});
                    auto pos = ui::GetItemRectMin();
                    icon(ui::GetWindowDrawList(), {pos.x + 30, pos.y + 30}, 54, {code, brush.dir}, true);
                    ui::EndTooltip();
                }
            }
            const char *names[] = {"North", "East", "South", "West"};
            if (ui::Button("Rotate   R"))
                brush.dir = (brush.dir + 1) % 4;
            ui::SameLine();
            ui::TextColored(accent, "%s", names[brush.dir]);
            ui::SameLine();
            ui::Dummy({42, 32});
            auto p = ui::GetItemRectMin();
            if (brush.kind != '*')
                icon(ui::GetWindowDrawList(), {p.x + 21, p.y + 16}, 30, brush, true);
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
            }
            ui::SameLine();
            if (ui::Button("Demo")) {
                checkpoint();
                map = Layout::demo();
                focus = {7, 7};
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
                    if (map.start() >= 0)
                        focus = Layout::cell(map.start());
                } else
                    message = "Missing or incompatible map";
            }
            ui::TextColored(accent, "%s", message.c_str());
            ui::TextWrapped("Drag Draw to lay roads and corners. Right-drag erases. R or wheel rotates. "
                            "Middle-click sets the preview center.");
            if (!route.connected)
                ui::TextColored(accent, "Draw a road or place a start.");
        }
        ui::End();
        if (preview)
            return;
        ui::SetNextWindowPos({332, 0});
        ui::SetNextWindowSize({std::max(w - 332, 1.f), h});
        ui::SetNextWindowBgAlpha(1);
        ui::Begin("Terrain", nullptr, flags);
        float size = std::max(1.f, std::min(w - 360, h - 70) / gridSize);
        float width = size * gridSize;
        ImVec2 origin{332 + (w - 332 - width) / 2, (h - width) / 2};
        auto draw = ui::GetWindowDrawList();
        draw->AddText({origin.x, origin.y - 25}, IM_COL32(185, 210, 218, 255),
                      "16 x 16    /    136 m per tile");
        draw->AddText({origin.x, origin.y + width + 8}, IM_COL32(87, 237, 194, 255),
                      "Mint: race route    /    Grey: free drive");
        ui::SetCursorScreenPos(origin);
        ui::InvisibleButton("map", {width, width},
                            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        auto mouse = ui::GetMousePos();
        glm::ivec2 hover(-1);
        if (ui::IsMousePosValid(&mouse))
            hover = {int(std::floor((mouse.x - origin.x) / size)),
                     int(std::floor((mouse.y - origin.y) / size))};
        if (ui::IsItemHovered() || ui::IsItemActive()) {
            if (ui::IsMouseDown(0) || ui::IsMouseDown(1)) {
                paint(hover, ui::IsMouseDown(1));
                route = map.trace();
            }
            if (ui::IsMouseClicked(2) && Layout::inside(hover))
                focus = hover;
        }
        std::array<bool, gridSize * gridSize> active{};
        for (int i = 0; i < route.connected; i++)
            active[Layout::index(route.legs[i].cell)] = true;
        for (int i = 0; i < int(map.tiles.size()); ++i) {
            auto cell = Layout::cell(i);
            ImVec2 pos{origin.x + cell.x * size, origin.y + cell.y * size};
            bool over = cell == hover;
            draw->AddRectFilled(pos, {pos.x + size - 1, pos.y + size - 1},
                                over        ? IM_COL32(68, 128, 133, 255)
                                : active[i] ? IM_COL32(22, 78, 78, 255)
                                            : IM_COL32(31, 57, 63, 255),
                                2);
            auto t = over && brush.kind != '*' && !ui::IsMouseDown(1) ? brush : map.tiles[i];
            if (t.kind == 'W') {
                bool right = map.get(cell + glm::ivec2(1, 0)).kind == 'W';
                bool below = map.get(cell + glm::ivec2(0, 1)).kind == 'W';
                draw->AddRectFilled(pos, {pos.x + size + (right ? 1 : -1), pos.y + size + (below ? 1 : -1)},
                                    IM_COL32(34, 115, 173, 255));
            }
            icon(draw, {pos.x + size / 2, pos.y + size / 2}, size, t, active[i]);
        }
        ui::End();
    }
};
