#pragma once
#include "layout.hpp"
#include <algorithm>

// Signed distance samples shared by the shore mesh, terrain and vehicle contacts.
struct WaterField {
    static constexpr int step = 4, size = gridSize * int(tileSize) / step + 3;
    static constexpr float origin = -(gridSize + 1) * tileSize * .5f - step;
    std::vector<float> field;
    float at(int x, int z) const { return field[z * size + x]; }
    static glm::vec3 point(int x, int z) { return {origin + x * step, 0, origin + z * step}; }
    float depth(glm::vec3 p) const {
        if (field.empty())
            return -12;
        auto q = (glm::vec2(p.x, p.z) - origin) / float(step);
        if (q.x < 0 || q.y < 0 || q.x >= size - 1 || q.y >= size - 1)
            return -12;
        int x = int(q.x), z = int(q.y);
        auto t = glm::fract(q);
        float a = at(x, z), b = at(x + 1, z + 1);
        return a * (1 - std::max(t.x, t.y)) + b * std::min(t.x, t.y) +
               (t.x > t.y ? at(x + 1, z) : at(x, z + 1)) * std::abs(t.x - t.y);
    }
    void add(const Layout &map, glm::ivec2 cell, std::vector<glm::vec3> &reflectors) {
        if (field.empty())
            field.assign(size * size, -12);
        auto rect = [&](glm::vec2 center, glm::vec2 half) {
            glm::ivec2 lo = glm::max(glm::ivec2(0), glm::ivec2((center - half - origin) / float(step)) - 1);
            glm::ivec2 hi =
                glm::min(glm::ivec2(size - 1), glm::ivec2((center + half - origin) / float(step)) + 1);
            for (int z = lo.y; z <= hi.y; ++z)
                for (int x = lo.x; x <= hi.x; ++x) {
                    auto p = point(x, z);
                    auto d = half - glm::abs(glm::vec2(p.x, p.z) - center);
                    float &value = field[z * size + x];
                    value = std::max(value, std::min(d.x, d.y));
                }
        };
        auto p = Layout::center(cell);
        glm::vec2 center(p.x, p.z);
        rect(center, glm::vec2(tileSize / 2));
        for (auto dir : directions) {
            Tile next = map.get(cell + dir);
            if (next.kind == 'W') {
                rect(center + glm::vec2(dir) * (tileSize / 2), glm::vec2(tileSize / 2));
            } else if (next.road() && !next.crossing() && next.kind != 'T' &&
                       (next.corner() || glm::dot(glm::vec2(dir), glm::vec2(directions[next.dir])) == 0)) {
                rect(center + glm::vec2(dir) * (tileSize / 2), glm::vec2(tileSize / 2));
                reflectors.push_back(Layout::center(cell + dir));
            }
        }
    }
    void clearRoad(glm::vec3 p) {
        if (field.empty())
            return;
        int i = int((p.x - origin) / step), j = int((p.z - origin) / step);
        for (int z = std::max(0, j - 5); z <= std::min(j + 5, size - 1); ++z)
            for (int x = std::max(0, i - 5); x <= std::min(i + 5, size - 1); ++x) {
                float &v = field[z * size + x];
                if (v <= -10)
                    continue;
                glm::vec3 d = point(x, z) - p;
                v = std::min(v, glm::length(glm::vec2(d.x, d.z)) - 8.5f);
            }
    }
    void join() {
        if (field.empty())
            return;
        // Expanded rectangles can meet exactly on a grid line. Rebuild the
        // near-shore distances from dry samples, not individual tile borders.
        for (int z = 1; z < size - 1; z++)
            for (int x = 1; x < size - 1; x++) {
                float &value = field[z * size + x];
                if (value == 0 &&
                    ((at(x - 1, z) > 0 && at(x + 1, z) > 0) || (at(x, z - 1) > 0 && at(x, z + 1) > 0)))
                    value = step;
            }
        for (int level = step; level < 12; level += step)
            for (int z = 1; z < size - 1; z++)
                for (int x = 1; x < size - 1; x++) {
                    float &value = field[z * size + x];
                    if (value >= level &&
                        std::min({at(x - 1, z), at(x + 1, z), at(x, z - 1), at(x, z + 1)}) >= level)
                        value = std::max(value, float(level + step));
                }
    }
};
