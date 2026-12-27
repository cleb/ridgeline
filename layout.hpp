#pragma once
#include <glm/glm.hpp>
#include <array>
#include <string>
#include <string_view>
#include <vector>

constexpr int gridSize = 16;
constexpr float tileSize = 136;
constexpr float turf = -.085f;
constexpr std::string_view roads = "ASCBXOHKTDIPJZUVQdiRrLjebg";
constexpr bool legacyDeck(char kind) { return kind == 'e' || kind == 'b'; }
constexpr bool raised(char kind) { return kind == 'R' || kind == 'r' || kind == 'L' || legacyDeck(kind); }
constexpr bool jumpRamp(char kind) { return kind == 'J' || kind == 'j'; }
constexpr bool guarded(char kind) { return raised(kind) || kind == 'U'; }
constexpr std::string_view scenery = "FWGYME";
const glm::ivec2 directions[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
struct Tile {
    char kind = '.';
    int dir = 0;
    int elevation = 2;
    float height() const { return (raised(kind) || jumpRamp(kind) ? 6.f : 12.f) * elevation; }
    bool operator==(const Tile &) const = default;
    bool road() const { return roads.find(kind) != roads.npos; }
    bool corner() const {
        return kind == 'C' || kind == 'B' || kind == 'd' || kind == 'i' || kind == 'r' || kind == 'b';
    }
    bool crossing() const { return kind == 'X' || kind == 'V'; }
    int exit(int incoming) const {
        if (!road())
            return -1;
        if (corner()) {
            if (incoming == dir)
                return (dir + 1) % 4;
            if (incoming == (dir + 3) % 4)
                return (dir + 2) % 4;
            return -1;
        }
        if (crossing() || incoming == dir || (kind != 'A' && incoming == (dir + 2) % 4))
            return incoming;
        return -1;
    }
};
struct Leg {
    glm::ivec2 cell;
    int in, out;
    char kind;
};
struct Route {
    std::vector<Leg> legs;
    int connected = 0;
    bool closed = false;
};
struct Terrain {
    static constexpr int subdivisions = 8, size = gridSize * subdivisions + 1;
    static constexpr float step = tileSize / subdivisions, origin = -(gridSize + 1) * tileSize / 2;
    static constexpr int bottom = -16, top = 64;
    std::array<signed char, size * size> levels{};
    bool operator==(const Terrain &) const = default;
    static bool inside(glm::ivec2 p) { return p.x >= 0 && p.y >= 0 && p.x < size && p.y < size; }
    static glm::ivec2 node(glm::vec3 p) {
        return glm::ivec2(glm::round((glm::vec2(p.x, p.z) - origin) / step));
    }
    static glm::vec3 point(glm::ivec2 p) { return {origin + p.x * step, 0, origin + p.y * step}; }
    int get(glm::ivec2 p) const { return inside(p) ? levels[p.y * size + p.x] : 0; }
    void set(glm::ivec2 p, int value) {
        if (inside(p))
            levels[p.y * size + p.x] = glm::clamp(value, bottom, top);
    }
};
struct Layout {
    std::array<Tile, gridSize * gridSize> tiles{};
    Terrain terrain;
    bool operator==(const Layout &) const = default;
    static bool inside(glm::ivec2 p) { return p.x >= 0 && p.y >= 0 && p.x < gridSize && p.y < gridSize; }
    static int index(glm::ivec2 p) { return p.y * gridSize + p.x; }
    static glm::ivec2 cell(int i) { return {i % gridSize, i / gridSize}; }
    static glm::vec3 center(glm::ivec2 p) {
        return {(p.x - gridSize / 2) * tileSize, 0, (p.y - gridSize / 2) * tileSize};
    }
    Tile get(glm::ivec2 p) const { return inside(p) ? tiles[index(p)] : Tile{}; }
    int start() const {
        for (int i = 0; i < int(tiles.size()); ++i)
            if (tiles[i].kind == 'A')
                return i;
        return -1;
    }
    void put(glm::ivec2 p, Tile t) {
        if (!inside(p))
            return;
        Tile oldTile = get(p);
        if (t.kind == 'E' && oldTile.kind == 'T') {
            oldTile.elevation = t.elevation;
            t = oldTile;
        } else if (t.kind == 'T' && oldTile.kind == 'E')
            t.elevation = oldTile.elevation;
        if (t.kind == 'A') {
            int old = start();
            if (old >= 0)
                tiles[old].kind = 'S';
        }
        tiles[index(p)] = t;
    }
    Route trace() const {
        Route result;
        std::array<int, gridSize * gridSize> used{};
        auto add = [&](glm::ivec2 p, int in, int out) {
            Tile t = get(p);
            int mask = t.crossing() ? 1 << (in % 2) : 3;
            if (used[index(p)] & mask)
                return false;
            used[index(p)] |= mask;
            char kind = t.kind;
            if (jumpRamp(kind) && in != t.dir)
                kind = kind == 'J' ? 'j' : 'J';
            if (kind == 'd')
                kind = 'D';
            if (kind == 'i')
                kind = 'I';
            if (t.crossing())
                kind = t.kind == 'V' && t.dir % 2 == in % 2 ? 'U' : 'S';
            result.legs.push_back({p, in, out, kind});
            return true;
        };
        int first = start();
        if (first >= 0) {
            glm::ivec2 p = cell(first);
            int dir = tiles[first].dir;
            while (inside(p)) {
                int out = get(p).exit(dir);
                if (out < 0 || !add(p, dir, out))
                    break;
                dir = out;
                p += directions[dir];
                if (p == cell(first) && dir == tiles[first].dir) {
                    result.closed = true;
                    break;
                }
            }
        }
        result.connected = int(result.legs.size());
        // Retain disconnected roads and both decks of crossings for free driving.
        for (int i = 0; i < int(tiles.size()); ++i) {
            Tile t = tiles[i];
            if (!t.road())
                continue;
            add(cell(i), t.dir, t.exit(t.dir));
            if (t.crossing())
                add(cell(i), (t.dir + 1) % 4, (t.dir + 1) % 4);
        }
        return result;
    }
    std::string encode() const {
        std::string code = "RG4:";
        for (auto t : tiles) {
            code += t.kind;
            code += char('0' + t.dir);
            code += char('0' + t.elevation);
        }
        for (int height : terrain.levels)
            code += char('!' + height - Terrain::bottom);
        return code;
    }
    bool decode(std::string_view code) {
        Layout next;
        bool sculpted = code.starts_with("RG3:") || code.starts_with("RG4:");
        if (code.starts_with("RG1:") || code.starts_with("RG2:") || sculpted) {
            int stride = code[2] == '1' ? 2 : 3;
            size_t end = 4 + tiles.size() * stride;
            if (code.size() != end + (sculpted ? terrain.levels.size() : 0))
                return false;
            if (sculpted)
                for (auto &level : next.terrain.levels) {
                    int height = code[end++] - '!' + Terrain::bottom;
                    if (height < Terrain::bottom || height > Terrain::top)
                        return false;
                    level = height;
                }
            for (int i = 0; i < int(tiles.size()); ++i) {
                int pos = 4 + stride * i;
                Tile t{code[pos], code[pos + 1] - '0', stride == 3 ? code[pos + 2] - '0' : 2};
                // Preserve the old self-ramping decks and single-tile jumps on import.
                if (code[2] != '4')
                    t.kind = t.kind == 'R' ? 'e' : t.kind == 'r' ? 'b' : t.kind == 'J' ? 'g' : t.kind;
                if (t.dir < 0 || t.dir > 3 || t.elevation < 1 || t.elevation > 4 ||
                    (!t.road() && t.kind != '.' && scenery.find(t.kind) == scenery.npos) ||
                    (t.kind == 'A' && next.start() >= 0))
                    return false;
                next.tiles[i] = t;
            }
        } else {
            // Import the old sequential format, centering its footprint on the grid.
            if (code.empty() || code.size() > 48 || code.find_first_not_of("SLROH") != code.npos)
                return false;
            glm::ivec2 p(0), lo(0), hi(0);
            int dir = 0;
            std::vector<std::pair<glm::ivec2, Tile>> pieces;
            if (code.front() != 'S')
                pieces.push_back({{0, 1}, {'A', 0}});
            for (char k : code) {
                Tile t{k, dir};
                if (k == 'L' || k == 'R') {
                    t = {'B', k == 'L' ? (dir + 1) % 4 : dir};
                    dir = (dir + (k == 'L' ? 3 : 1)) % 4;
                }
                if (pieces.empty())
                    t.kind = 'A';
                pieces.push_back({p, t});
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
                p += directions[dir];
            }
            for (auto [pos, t] : pieces) {
                pos += (glm::ivec2(gridSize - 1) - (hi - lo)) / 2 - lo;
                if (!inside(pos) || next.get(pos).road())
                    return false;
                next.put(pos, t);
            }
        }
        *this = next;
        return true;
    }
    static Layout demo() {
        Layout map;
        map.decode("SOSHRRSOSHRR");
        map.put({7, 7}, {'T', 0});
        map.put({8, 6}, {'U', 2});
        map.put({8, 8}, {'Q', 2});
        for (int z = 5; z <= 10; z++) {
            map.put({6, z}, {'F', 0});
            map.put({9, z}, {'F', 0});
        }
        map.put({6, 9}, {'G', 3});
        map.put({9, 7}, {'W', 0});
        map.put({9, 8}, {'W', 0});
        map.put({10, 7}, {'W', 0});
        map.put({9, 6}, {'M', 0});
        map.put({6, 6}, {'Y', 3});
        map.put({5, 7}, {'E', 0});
        return map;
    }
};
