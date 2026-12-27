#pragma once
#include "layout.hpp"
#include "water.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/noise.hpp>
#include <random>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace glm;
using std::abs;
using std::cos;
using std::exp;
using std::sin;
constexpr float piF = 3.14159265f;
constexpr vec3 Y(0, 1, 0);
// Layout::trace represents dirt/ice bends and the lower deck of a crossing as D/I/S.
constexpr bool followsTerrain(char kind) {
    return std::string_view("ASCDIKZ").find(kind) != std::string_view::npos;
}
struct Frame {
    vec3 p{}, f{0, 0, -1}, r{1, 0, 0};
    float s = 0, heading = 0;
    char kind = 'S';
    float phase = 0;
    bool separate = false, seam = false;
    // A frame describes the strip ending at it, including empty space beyond a jump lip.
    bool gap() const {
        return (kind == 'J' && phase > .8f) || (kind == 'j' && phase <= .2f) ||
               (kind == 'g' && phase > .375f && phase <= .625f);
    }
    bool hasDeck() const { return !separate && !seam && !gap(); }
    vec3 up() const { return cross(r, f); }
    vec3 at(float x, float y, float z = 0) const { return p + r * x + up() * y + f * z; }
    Frame turned(float angle) const {
        Frame result = *this;
        result.f = f * cos(angle) + r * sin(angle);
        result.r = r * cos(angle) - f * sin(angle);
        return result;
    }
};
struct Tunnel {
    Frame axis;
    float peak;
    static constexpr float length = 56, width = 60;
    float roof(float x, float z) const {
        float rise = 1 - smoothstep(0.f, length, abs(z));
        float cover = 1 - smoothstep(9.f, width, abs(x));
        float rock = 1.4f * simplex(vec2(x, z) * .077f) + .55f * simplex(vec2(x, z) * .23f);
        return mix(turf, 10.5f + (peak - 10.5f + rock) * rise, cover);
    }
    float surface(float x, float z) const {
        if (abs(z) <= length) {
            // Match the 3 x 4 metre triangles of the rendered embankment. Sampling
            // the rock noise between vertices creates invisible bumps and walls.
            float left = floor(x / 3) * 3, back = floor(z / 4) * 4;
            float u = (x - left) / 3, v = (z - back) / 4;
            float edge = u > v ? roof(left + 3, back) : roof(left, back + 4);
            return roof(left, back) * (1 - std::max(u, v)) + edge * abs(u - v) +
                   roof(left + 3, back + 4) * std::min(u, v);
        }
        float apron = 10 * smoothstep(10.f, 25.f, abs(x));
        if (apron <= 0)
            return turf;
        return mix(roof(x, length), turf, clamp((abs(z) - length) / apron, 0.f, 1.f));
    }
};
struct Course {
    struct RoadBlock {
        Frame frame;
        vec3 half;
        size_t deckStrip = 0;
    };
    std::vector<RoadBlock> blocks, supports;
    struct Roof {
        Frame base;
        vec3 center, size;
        float top() const { return base.p.y + center.y + size.y * .5f; }
        bool contains(vec3 p) const {
            vec3 d = p - base.p;
            return abs(dot(d, base.r)) <= size.x * .5f && abs(dot(d, base.f)) <= size.z * .5f;
        }
    };
    std::vector<Roof> roofs;
    std::vector<Frame> path;
    std::vector<int> ends;
    std::vector<vec2> spans;
    std::vector<std::pair<Frame, char>> props;
    struct VergeObject {
        vec3 position;
        ivec2 cell;
        float radius;
    };
    std::vector<VergeObject> vergeObjects;
    std::vector<Tunnel> tunnels;
    WaterField water;
    std::vector<vec3> reflectors;
    vec3 center{}, half{};
    float spacing = 0;
    std::vector<float> heights;
    bool closed = false, sculpted = false;
    float length() const { return spans.empty() ? 0 : spans.front().y; }
    explicit Course(const Layout &layout, bool workshop = false) {
        Route route = layout.trace();
        closed = route.closed;
        sculpted = layout.terrain != Terrain{};
        std::mt19937 trees(305);
        std::uniform_real_distribution<float> scatter(-58, 58);
        for (int i = 0; i < int(layout.tiles.size()); ++i) {
            Tile t = layout.tiles[i];
            if (t.kind == 'W' || t.kind == 'I' || t.kind == 'i')
                reflectors.push_back(Layout::center(Layout::cell(i)));
            if (t.kind == 'T') {
                Frame axis = Frame{}.turned(t.dir * piF / 2);
                axis.p = Layout::center(Layout::cell(i));
                tunnels.push_back({axis, t.height()});
            }
            if (t.road() || t.kind == '.')
                continue;
            Frame prop = Frame{}.turned(t.dir * piF / 2);
            prop.kind = t.kind;
            prop.p = Layout::center(Layout::cell(i));
            if (t.kind == 'W') {
                water.add(layout, Layout::cell(i), reflectors);
                continue;
            }
            props.push_back({prop, t.kind});
            if (t.kind == 'F') {
                for (int j = 0; j < 90; j++) {
                    Frame tree = prop;
                    tree.p.x += scatter(trees);
                    tree.p.z += scatter(trees);
                    props.push_back({tree, 'F'});
                }
            }
        }
        for (int leg = 0; leg < int(route.legs.size()); ++leg) {
            auto [cell, in, out, c] = route.legs[leg];
            Tile tile = layout.get(cell);
            float deck = tile.height();
            bool uphill = tile.dir == in;
            auto joint = [&](int dir) {
                Tile neighbor = layout.get(cell + directions[dir]);
                return legacyDeck(c) && legacyDeck(neighbor.kind) && neighbor.exit(dir) >= 0
                           ? std::min(deck, neighbor.height())
                           : 0.f;
            };
            float entry = joint((in + 2) % 4), exit = joint(out);
            if (c == 'R' || c == 'r' || c == 'j' || (c == 'L' && !uphill))
                entry = deck;
            if (leg == 0 || leg >= route.connected) {
                Frame start = Frame{}.turned(in * piF / 2);
                start.p = Layout::center(cell) - start.f * (tileSize / 2);
                start.p.y = entry;
                start.kind = c;
                start.separate = true;
                if (!path.empty())
                    start.s = path.back().s + 1;
                path.push_back(start);
                spans.push_back({start.s, start.s});
            } else if (abs(path.back().p.y - entry) > .01f) {
                // Don't stretch the last road triangle into a ramp at a vertical step.
                Frame start = path.back();
                start.kind = c;
                start.phase = 0;
                start.p.y = entry;
                start.s += .01f;
                start.seam = true;
                path.push_back(start);
            }
            Frame a = path.back();
            a.separate = a.seam = false;
            a.kind = c;
            a.phase = 0;
            auto append = [&](Frame b, float phase) {
                b.phase = phase;
                b.s = path.back().s + distance(b.p, path.back().p);
                path.push_back(b);
            };
            int count = c == 'O' || c == 'Q' ? 192 : c == 'S' || c == 'D' || c == 'I' || c == 'A' ? 34 : 80;
            if (sculpted && followsTerrain(c))
                count = 80; // Include the terrain nodes along straight roads.
            if (c == 'O') {
                for (int i = 1; i <= 10; i++)
                    append(Frame{a.at(0, 0, i * 4), a.f, a.r, 0, a.heading, c}, 0);
                a = path.back();
            }
            for (int i = 1; i <= count; i++) {
                float t = float(i) / count, u = 2 * piF * t;
                Frame b = a;
                b.p = a.at(0, 0, tileSize * t);
                if (c == 'H' || c == 'U' || c == 'g') {
                    float height = c == 'H' ? 8 : c == 'g' ? 3 : 5;
                    b.p = a.at(0, height * (1 - cos(u)), tileSize * t);
                    b.f = normalize(a.f * tileSize + Y * (2 * height * piF * sin(u)));
                }
                if (c == 'Q') {
                    // Wrap the road around a horizontal axis instead of twisting it in place.
                    float roll = 2 * piF * smoothstep(0.f, 1.f, t), rate = 12 * piF * t * (1 - t);
                    float sn = sin(roll), cs = cos(roll);
                    b.p = a.at(8 * sn, 8 * (1 - cs) + 6.5f * (1 - cos(u)), tileSize * t);
                    b.f = normalize(a.f * tileSize + (a.r * cs + Y * sn) * (8 * rate) +
                                    Y * (13 * piF * sin(u)));
                    b.r = normalize(cross(b.f, Y * cs - a.r * sn));
                    // Unwrap the helix: its circumference is lateral travel in the banked frame.
                    b.heading += std::atan2(8 * rate, tileSize);
                }
                if (c == 'K') {
                    float side = layout.get(cell).dir == in ? 1 : -1;
                    b.p = a.at(side * 8 * (1 - cos(u)), 0, tileSize * t);
                    float angle = std::atan2(side * 16 * piF * sin(u), tileSize);
                    b.f = a.f * cos(angle) + a.r * sin(angle);
                    b.r = cross(b.f, Y);
                    b.heading += angle;
                }
                if (in != out) {
                    float d = out == (in + 1) % 4 ? 1 : -1, v = u * .25f,
                          bank = c == 'B' ? .31f * d * sin(u * .5f) : 0;
                    b.heading += d * v;
                    b.p = a.at(d * 68 * (1 - cos(v)), 6.f * sin(abs(bank)), 68 * sin(v));
                    b.f = a.f * cos(v) + a.r * (d * sin(v));
                    b.r = cross(b.f, Y) * cos(bank) - Y * sin(bank);
                }
                if (c == 'O') {
                    // Offset the exit by one road width so the loop never intersects itself.
                    b.p = a.at(15 * t * t * (3 - 2 * t), 19 * (1 - cos(u)), 19 * sin(u));
                    vec3 tangent = a.f * cos(u) + Y * sin(u);
                    b.f = normalize(tangent * (38 * piF) + a.r * (90 * t * (1 - t)));
                    // Measure steering in the loop's rotating pitch plane, even when inverted.
                    b.heading += std::atan2(dot(b.f, a.r), dot(b.f, tangent));
                    b.r = normalize(cross(b.f, cross(a.r, tangent)));
                }
                if (i == count) {
                    b.f = in == out ? a.f : out == (in + 1) % 4 ? a.r : -a.r;
                    b.r = cross(b.f, Y);
                    b.p.y = 0;
                }
                if (c == 'R' || c == 'r') {
                    b.p.y = deck;
                } else if (c == 'L') {
                    float q = clamp(((uphill ? t : 1 - t) - .4f) / .6f, 0.f, 1.f);
                    b.p.y = deck * smoothstep(0.f, 1.f, q);
                    float slope = deck * 6 * q * (1 - q) / (.6f * tileSize);
                    b.f = normalize(a.f + Y * (uphill ? slope : -slope));
                } else if (jumpRamp(c)) {
                    float q = std::min(1.f, (c == 'J' ? t : 1 - t) / .8f);
                    b.p.y = deck * q * q;
                    if (i != count)
                        b.f = normalize(a.f + Y * ((c == 'J' ? 2 : -2) * deck * q / (.8f * tileSize)));
                } else if (legacyDeck(c)) {
                    // Meet neighboring decks at a common, level seam in either travel direction.
                    float q = 2 * std::min(t, 1 - t), edge = t < .5f ? entry : exit;
                    float run = in == out ? tileSize : tileSize * piF / 4;
                    float slope = (deck - edge) * 12 * q * (1 - q) / run;
                    b.p.y = mix(edge, deck, smoothstep(0.f, 1.f, q));
                    b.f = normalize(b.f + Y * (t < .5f ? slope : -slope));
                }
                append(b, t);
            }
            if (c == 'O') {
                for (int i = 1; i <= 48; i++) {
                    float t = i / 48.f;
                    Frame b = a;
                    b.p = a.at(15 * (1 - t * t * (3 - 2 * t)), 0, 96 * t);
                    float angle = std::atan2(-90 * t * (1 - t), 96.f);
                    b.f = a.f * cos(angle) + a.r * sin(angle);
                    b.r = cross(b.f, Y);
                    b.heading += angle;
                    append(b, 1);
                }
            }
            ends.push_back(int(path.size() - 1));
            spans.back().y = path.back().s;
            if (c == 'Z')
                for (int i = 1; i <= 4; i++) {
                    Frame cone = a;
                    cone.p = a.at(i % 2 ? 3.5f : -3.5f, 0, i * 27.f);
                    props.push_back({cone, 'Z'});
                }
        }
        water.join();
        for (auto &f : path)
            water.clearRoad(f.p);
        // Keep tile coordinates for editing, but place scenery on the near verge.
        for (auto &[prop, kind] : props) {
            if (kind == 'Z' || kind == 'E')
                continue;
            float clearance = kind == 'F' ? 14 : kind == 'G' ? 29 : kind == 'M' ? 32 : 23;
            vec3 offset{};
            float nearest = tileSize * 1.25f;
            for (size_t i = 0; i < path.size(); i += 4) {
                vec3 d = prop.p - path[i].p;
                d.y = 0;
                float dist = glm::length(d);
                if (dist < nearest) {
                    offset = d;
                    nearest = dist;
                }
            }
            if (nearest <= clearance || nearest >= tileSize * 1.25f)
                continue;
            float gap = kind == 'F' ? clearance + .54f * (nearest - 68) : clearance;
            vec3 roadside = prop.p - offset * (1 - gap / nearest);
            bool blocked = false;
            for (auto &t : tunnels) {
                vec3 delta = roadside - t.axis.p;
                if (abs(dot(delta, t.axis.r)) < 70 && abs(dot(delta, t.axis.f)) < 68)
                    blocked = true;
            }
            if (!blocked && water.depth(roadside) < -2) {
                if (workshop) {
                    ivec2 cell = round(vec2(prop.p.x, prop.p.z) / tileSize) + vec2(gridSize / 2);
                    float radius = kind == 'G' ? 16 : kind == 'Y' ? 12 : 5;
                    vergeObjects.push_back({roadside, cell, radius});
                }
                prop.p = roadside;
            }
        }
        vec3 lo = path.empty() ? vec3(0) : path.front().p, hi = lo;
        for (auto p : reflectors) {
            lo = min(lo, p);
            hi = max(hi, p);
        }
        for (auto &f : path) {
            lo = min(lo, f.p);
            hi = max(hi, f.p);
        }
        for (auto &[f, k] : props) {
            lo = min(lo, f.p);
            hi = max(hi, f.p);
        }
        // Align authored terrain vertices in both the workshop and the race.
        if (workshop || sculpted) {
            lo = Layout::center({0, 0}) - vec3(tileSize / 2);
            hi = Layout::center({gridSize - 1, gridSize - 1}) + vec3(tileSize / 2);
        }
        center = (lo + hi) * .5f;
        center.y = 0;
        half = (hi - lo) * .5f;
        spacing = workshop || sculpted ? Terrain::step : (std::max(half.x, half.z) + 1000) / 130;
        Terrain graded = layout.terrain;
        if (sculpted) {
            // Grade whole terrain triangles beneath roads without changing the saved layer.
            for (auto &f : path) {
                if (followsTerrain(f.kind))
                    continue;
                ivec2 node = Terrain::node(f.p);
                float clearance = guarded(f.kind) ? std::max(0.f, f.p.y - 4.f) : 0.f;
                for (int x = -3; x <= 3; ++x)
                    for (int z = -3; z <= 3; ++z) {
                        ivec2 p = node + ivec2(x, z);
                        vec3 delta = Terrain::point(p) - f.p;
                        float fade = smoothstep(32.f, 58.f, glm::length(vec2(delta.x, delta.z)));
                        float level = layout.terrain.get(p);
                        float limit = level < 0 ? Terrain::bottom * smoothstep(0.f, 4.f, clearance) : clearance;
                        int value = int(round(mix(limit, level, fade)));
                        if (abs(value) < abs(graded.get(p)))
                            graded.set(p, value);
                    }
            }
        }
        heights.reserve(261 * 261);
        for (int i = -130; i <= 130; i++)
            for (int j = -130; j <= 130; j++) {
                vec2 q = vec2(i, j) * spacing;
                float d = glm::length(max(abs(q) - vec2(half.x, half.z), vec2(0)));
                float ridge = 1 - abs(simplex(q * .0023f));
                float h = 87 + 166 * ridge * ridge + 64 * simplex(q * .0015f + 17.f) +
                          31 * simplex(q * .008f) + 9 * simplex(q * .022f);
                vec2 world = q + vec2(center.x, center.z);
                ivec2 cell = round(world / tileSize) + vec2(gridSize / 2);
                vec2 offset = world - (vec2(cell) - vec2(gridSize / 2)) * tileSize;
                Tile tile = layout.get(cell);
                float hill =
                    tile.kind == 'E' ? tile.height() * (1 - smoothstep(0.f, 58.f, glm::length(offset))) : 0;
                float depth = water.depth({world.x, 0, world.y});
                if (sculpted && tile.kind != 'T')
                    hill += graded.get(ivec2(i, j) + Terrain::size / 2) * smoothstep(0.f, 12.f, -depth);
                if (depth > 0)
                    hill = -2.6f * smoothstep(0.f, 32.f, depth);
                heights.push_back(turf + hill + smoothstep(190.f, 550.f, d) * std::max(8.f, h));
            }
        if (sculpted) {
            fitRoads();
            for (auto &[prop, kind] : props)
                if (kind == 'Z')
                    alignToGround(prop);
                else if (kind != 'E')
                    prop.p.y = ground(prop.p) - turf;
        }
        buildBlocks();
    }
    float grade(vec3 p, vec3 direction) const {
        return (ground(p + direction * 2.f) - ground(p - direction * 2.f)) * .25f;
    }
    void alignToGround(Frame &frame) const {
        frame.p.y = ground(frame.p) - turf;
        frame.f = normalize(vec3(frame.f.x, 0, frame.f.z));
        frame.r = cross(frame.f, Y);
        frame.f = normalize(frame.f + Y * grade(frame.p, frame.f));
        frame.r += Y * grade(frame.p, frame.r);
        frame.r = normalize(frame.r - frame.f * dot(frame.r, frame.f));
    }
    void fitRoads() {
        // Build the planar route first so pitch never changes the next tile's position or steering.
        int span = -1;
        for (size_t i = 0; i < path.size(); ++i) {
            auto &f = path[i];
            if (followsTerrain(f.kind)) {
                f.p.y = ground(f.p) - turf;
                f.f = normalize(f.f + Y * grade(f.p, f.f));
            }
            if (i)
                f.s = path[i - 1].s + (f.separate ? 1.f : f.seam ? .01f : distance(f.p, path[i - 1].p));
            if (f.separate)
                spans[++span].x = f.s;
            spans[span].y = f.s;
        }
    }
    void buildBlocks() {
        for (auto &[prop, kind] : props) {
            if (kind == 'Y')
                roofs.push_back({prop, {0, 8, 0}, {18, .75f, 18}});
            if (kind == 'G')
                roofs.push_back({prop, {0, 12, 0}, {34, .6f, 16}});
        }
        for (size_t i = 1; i < path.size(); ++i) {
            const Frame &a = path[i - 1], &b = path[i];
            if (!b.hasDeck() || followsTerrain(b.kind))
                continue;
            Frame mid = sample((a.s + b.s) * .5f);
            float halfLength = (b.s - a.s) * .5f;
            auto block = [&](float x, float y, float width, float height) {
                Frame axis = mid;
                axis.p = mid.at(x, y);
                blocks.push_back({axis, {width, height, halfLength}, y < 0 ? i : 0});
            };
            // Banked turns meet the grass on the inside; only the outer wall is a barrier.
            if (b.kind != 'B' && (a.p.y > .05f || b.p.y > .05f))
                block(0, -.24f, b.kind == 'Q' ? 7.5f : 6.f, .24f);
            for (float d : {-1.f, 1.f}) {
                if (guarded(b.kind))
                    block(d * 5.88f, .55f, .12f, .55f);
                if (b.kind == 'P')
                    block(d * 7, 2, 2, 2);
                if (b.kind == 'B' && mid.r.y * d > 0) {
                    Frame wall = mid;
                    wall.p = mid.at(6 * d, 0);
                    wall.p.y *= .5f;
                    wall.r = cross(wall.f, Y);
                    blocks.push_back({wall, {.1f, wall.p.y, halfLength * 1.1f}});
                }
                if (a.p.y > 2 && a.up().y > .88f && int(a.s / 12) != int(b.s / 12) &&
                    !(b.kind == 'U' && abs(b.phase - .5f) < .1f) && b.kind != 'Q') {
                    Frame post;
                    post.p = a.at(d * 4, -.4f);
                    float height = post.p.y + 1.4f - std::min(0.f, ground(post.p) - turf);
                    post.p.y -= height * .5f;
                    supports.push_back({post, {.395f, height * .5f, .575f}, i});
                }
            }
        }
        for (auto &t : tunnels)
            for (float d : {-1.f, 1.f}) {
                Frame wall = t.axis;
                wall.p = t.axis.at(d * 9, 5, 0);
                blocks.push_back({wall, {3, 5, 57}});
            }
    }
    bool blocked(const Frame &car, vec3 before) const {
        // Test the chassis above curb height against the local axes of each solid.
        // A car already overlapping a solid on road exit must still be able to leave.
        auto hit = [&](const RoadBlock &block) {
            const auto &f = block.frame;
            vec3 delta = car.p - f.p;
            if (abs(delta.x) > block.half.z + 12 || abs(delta.z) > block.half.z + 12)
                return false;
            // The deck shields its supports. A pitched chassis can overlap their
            // bounding boxes while its wheels are still above the local deck plane.
            if (block.deckStrip) {
                const auto &a = path[block.deckStrip - 1], &b = path[block.deckStrip];
                vec3 normal = cross(a.r, b.p - a.p);
                if (normal.y > 0 && dot(car.p - a.p, normal) >= -.1f * normal.y)
                    return false;
            }
            auto extent = [&](vec3 axis) {
                return 1.95f * abs(dot(axis, car.f)) + abs(dot(axis, car.r)) + .4f * abs(axis.y);
            };
            vec3 reach = block.half + vec3(extent(f.r), extent(f.up()), extent(f.f));
            auto clearance = [&](vec3 p) {
                vec3 d = p + Y * .94f - f.p;
                return std::max({abs(dot(d, f.r)) - reach.x, abs(dot(d, f.up())) - reach.y,
                                 abs(dot(d, f.f)) - reach.z});
            };
            float gap = clearance(car.p);
            return gap < 0 && gap < clearance(before);
        };
        return std::any_of(blocks.begin(), blocks.end(), hit) ||
               std::any_of(supports.begin(), supports.end(), hit);
    }
    vec3 vertex(int i, int j) const {
        return center + vec3(i * spacing, heights[(i + 130) * 261 + j + 130], j * spacing);
    }
    // Match the diagonal of the two triangles used to draw each terrain cell.
    float ground(vec3 p) const {
        for (auto &t : tunnels) {
            vec3 d = p - t.axis.p;
            float x = dot(d, t.axis.r), z = dot(d, t.axis.f);
            if (abs(x) < Tunnel::width && abs(z) < tileSize / 2)
                return t.surface(x, z);
        }
        vec2 q = clamp(vec2(p.x - center.x, p.z - center.z) / spacing, -130.f, 129.999f);
        ivec2 i = floor(q);
        vec2 uv = q - vec2(i);
        float a = vertex(i.x, i.y).y, d = vertex(i.x + 1, i.y + 1).y;
        float edge = uv.x > uv.y ? vertex(i.x + 1, i.y).y : vertex(i.x, i.y + 1).y;
        return a * (1 - std::max(uv.x, uv.y)) + edge * abs(uv.x - uv.y) + d * std::min(uv.x, uv.y);
    }
    Frame sample(float s) const {
        auto it =
            std::lower_bound(path.begin(), path.end(), s, [](const Frame &a, float x) { return a.s < x; });
        if (it == path.begin())
            return path.front();
        if (it == path.end())
            return path.back();
        const Frame &a = it[-1], &b = *it;
        if (b.separate || b.seam)
            return b;
        float t = (s - a.s) / (b.s - a.s);
        Frame out{mix(a.p, b.p, t), normalize(mix(a.f, b.f, t)), mix(a.r, b.r, t), s};
        out.heading = mix(a.heading, b.heading, t);
        out.kind = b.kind;
        out.phase = mix(a.phase > b.phase ? 0.f : a.phase, b.phase, t);
        out.r = normalize(out.r - out.f * dot(out.r, out.f));
        return out;
    }
    bool project(vec3 p, float &s, float &x, int &span) const {
        float best = 6.01f;
        bool found = false;
        int section = 0;
        for (size_t i = 1; i < path.size(); i++) {
            const Frame &a = path[i - 1], &b = path[i];
            if (b.separate) {
                ++section;
                continue;
            }
            if (!b.hasDeck())
                continue;
            bool surface = sculpted && followsTerrain(b.kind);
            if (!surface && (a.up().y < .8f || std::min(a.p.y, b.p.y) > 2.2f))
                continue;
            vec3 delta = p - a.p;
            if (abs(delta.x) > 12 || abs(delta.z) > 12)
                continue;
            vec3 forward = surface ? normalize(vec3(a.f.x, 0, a.f.z)) : a.f;
            float along = dot(delta, forward);
            if (surface)
                along *= (b.s - a.s) / dot(b.p - a.p, forward);
            if (along < (a.separate ? 0.f : -.1f) || along > b.s - a.s + (b.s == spans[section].y ? 0.f : .1f))
                continue;
            float at = clamp(a.s + along, a.s, b.s);
            Frame f = sample(at);
            float lateral = dot(p - f.p, f.r);
            float height = surface ? p.y - ground(p) : dot(p - f.p, f.up());
            if (abs(height) > .55f || abs(lateral) >= best)
                continue;
            best = abs(lateral);
            s = at;
            x = lateral;
            span = section;
            found = true;
        }
        return found;
    }
};
enum class State { Driving, Falling, Crashed, Finished, Splash };

struct Race {
    float s = 0, v = 0, x = 0, yaw = 0, time = 0;
    State state = State::Driving;
    Frame body, impact;
    vec3 velocity{}, cameraOffset{};
    quat initialRotation{1, 0, 0, 0};
    float elapsed = 0, side = 0, slip = 0;
    bool grass = false, jumping = false;
    int roof = -1;
    float gear = 1;
    bool braking = false;
    int span = 0;
    float travel = 0, launchTravel = 0;
    float covered = 0, furthest = 0, missedFinishUntil = 0;

    float rejoinLimit(const Course &track) const { return covered + .15f * track.length(); }
    bool missedRoute(const Course &track) const { return span == 0 && s > rejoinLimit(track); }

    Frame pose(const Course &track) const {
        if (state == State::Falling || state == State::Crashed || state == State::Splash || grass || jumping)
            return body;
        Frame road = track.sample(s);
        road.p += road.r * x;
        if (track.sculpted && followsTerrain(road.kind))
            track.alignToGround(road);
        return road.turned(yaw - road.heading);
    }

    void credit(const Course &track, float before) {
        // Only new, forward travel counts. Rejoining further ahead consumes the detour allowance.
        float start = std::max(before, furthest);
        if (span == 0 && s > start && before <= rejoinLimit(track)) {
            covered += s - start;
            furthest = s;
        }
    }

    void launch(Frame car, vec3 direction) {
        roof = -1;
        body = car;
        velocity = direction * v;
        launchTravel = travel;
        jumping = true;
    }

    bool terrainContact(const Course &track, Frame car, vec3 next, float dt) {
        // The ground can push the tires up, but cannot pull them down. Compare the
        // incoming and outgoing grades along the actual tire path, not the centerline.
        vec3 delta = next - car.p;
        float run = length(vec2(delta.x, delta.z));
        if (run < .001f || v < .1f)
            return true;
        constexpr float wheelbase = 2.6f;
        vec3 forward = vec3(delta.x, 0, delta.z) / run;
        float rise = track.ground(car.p) - track.ground(car.p - forward * wheelbase);
        // Gravity has one wheelbase of travel to settle the chassis over a grade break.
        if (rise * run / wheelbase - delta.y <= 9.81f * dt * wheelbase / v + .0001f)
            return true;
        launch(car, normalize(forward * wheelbase + Y * rise));
        return false;
    }

    void land(Frame surface) {
        jumping = false;
        vec3 normal = surface.up();
        float impact = -dot(velocity, normal);
        vec3 along = velocity + normal * impact;
        float speed = length(along);
        // A steep drop can wreck the car, but a glancing touchdown keeps its tangential speed.
        if (impact > 24 || (impact > 12 && impact > speed))
            return crash(surface, 1);
        float facing = std::atan2(dot(body.f, surface.r), dot(body.f, surface.f));
        yaw = surface.heading + facing;
        vec3 heading = along * gear;
        slip = std::remainder(facing - std::atan2(dot(heading, surface.r), dot(heading, surface.f)), 2 * piF);
        v = speed;
        body = surface.turned(facing);
    }

    void fly(const Course &track, float dt) {
        // Integrate in world space. The road below cannot turn or accelerate the car.
        vec3 before = body.p;
        body.p += velocity * dt - Y * (4.905f * dt * dt);
        velocity.y -= 9.81f * dt;
        v = length(velocity);
        float horizontal = length(vec2(velocity.x, velocity.z));
        // Let the chassis pitch gradually instead of snapping to the velocity vector.
        vec3 forward = normalize(vec3(body.f.x, 0, body.f.z));
        vec3 tangent = normalize(forward * horizontal + Y * (gear * velocity.y));
        body.f = normalize(mix(body.f, tangent, 1 - exp(-3.f * dt)));
        body.r = normalize(body.r - body.f * dot(body.r, body.f));

        for (int i = 0; i < int(track.roofs.size()); ++i) {
            auto &building = track.roofs[i];
            if (!building.contains(body.p) || body.p.y > building.top())
                continue;
            if (before.y < building.top()) {
                jumping = false;
                return crash(body, 1);
            }
            Frame surface;
            surface.p = body.p;
            surface.p.y = building.top();
            land(surface);
            if (state == State::Driving) {
                roof = i;
                grass = true;
            }
            return;
        }
        int section = 0;
        for (size_t i = 1; i < track.path.size(); ++i) {
            const Frame &a = track.path[i - 1], &b = track.path[i];
            if (b.separate)
                ++section;
            if (!b.hasDeck() || a.up().y < .4f)
                continue;
            vec3 delta = body.p - a.p;
            if (abs(delta.x) > 12 || abs(delta.z) > 12)
                continue;
            vec2 run(b.p.x - a.p.x, b.p.z - a.p.z);
            float t = dot(vec2(delta.x, delta.z), run) / std::max(.0001f, dot(run, run));
            if (t < 0 || t > 1)
                continue;
            Frame road = track.sample(mix(a.s, b.s, t));
            float offset = dot(body.p - road.p, road.r);
            if (abs(offset) > 6)
                continue;
            road.p += road.r * offset;
            if (track.sculpted && followsTerrain(road.kind))
                track.alignToGround(road);
            float gap = body.p.y - road.p.y;
            bool rail = guarded(b.kind) && abs(offset) > 4.76f;
            if (gap > (rail ? 1.1f : 0.f))
                continue;
            bool edge = a.seam || a.gap() || a.separate;
            if (gap < -.7f && !edge)
                continue;
            if (rail || (edge && gap < -.7f)) {
                jumping = false;
                return crash(body, offset < 0 ? -1 : 1);
            }
            if (dot(velocity, road.up()) > 0 && !edge)
                continue;
            land(road);
            if (state == State::Crashed)
                return;
            float from = s;
            int oldSpan = span;
            span = section;
            s = road.s;
            x = offset;
            if (!grass && span == oldSpan && s - from < abs(travel - launchTravel) * 1.25f + 2)
                credit(track, from);
            grass = false;
            return;
        }
        float ground = track.ground(body.p);
        if (track.water.depth(body.p) > 0 && body.p.y <= 0) {
            jumping = false;
            return enterWater(track, velocity);
        }
        if (track.blocked(body, before)) {
            jumping = false;
            return crash(body, 1);
        }
        if (body.p.y > ground)
            return;
        Frame surface;
        surface.p = body.p;
        track.alignToGround(surface);
        surface.p.y = ground;
        land(surface);
        grass = state == State::Driving;
    }

    float steering(float steer, float dt, float maxRate) const {
        return gear * steer * std::min(maxRate, v * .09f) * dt;
    }

    // Tire force can turn the velocity vector only so far in one time step.
    // Excess steering rotates the chassis but carries the old momentum through the turn.
    void traction(float dt, float turn, float lateralGrip, float brake) {
        slip = std::remainder(slip + turn, 2 * piF);
        float limit = lateralGrip * (1 - .48f * brake) * dt / std::max(1.f, v);
        slip -= clamp(slip, -limit, limit);
        if (v < 2)
            slip = 0;
        v *= exp(-dt * .52f * abs(sin(slip)));
    }
    void enterWater(const Course &track, vec3 motion) {
        state = State::Splash;
        elapsed = 0;
        vec3 direction = vec3(motion.x, 0, motion.z);
        direction = length(direction) > .01f ? normalize(direction) : vec3(0, 0, -1);
        impact = Frame{};
        impact.p = body.p;
        impact.p.y = 0;
        vec3 inward(
            track.water.depth(impact.p + vec3(1, 0, 0)) - track.water.depth(impact.p - vec3(1, 0, 0)), 0,
            track.water.depth(impact.p + vec3(0, 0, 1)) - track.water.depth(impact.p - vec3(0, 0, 1)));
        if (length(inward) > .05f)
            direction = normalize(direction + normalize(inward) * .72f);
        vec3 front = vec3(body.f.x, 0, body.f.z);
        impact.f = length(front) > .01f ? normalize(front) : direction;
        impact.r = cross(impact.f, Y);
        cameraOffset = Y * 4.1f - direction * 7.f + cross(direction, Y) * 4.1f;
        float distance = 0;
        while (distance < std::min(10.f, 1.8f + v * .19f) &&
               track.water.depth(impact.p + direction * (distance + .25f)) > 0)
            distance += .25f;
        velocity = direction * distance;
        side = clamp(v / 35.f, .35f, 1.6f);
        v = 0;
        body = impact;
    }
    void sink(float dt) {
        elapsed += dt;
        float t = elapsed;
        body = impact;
        body.p += velocity * (1 - exp(-t * 2.6f));
        body.p.y += .14f * sin(t * 8) * exp(-t) - 3.8f * smoothstep(.12f, 3.2f, t);
        float pitch = .68f * smoothstep(0.f, 2.5f, t) + .24f * sin(t * 6) * exp(-t);
        body.f = impact.f * cos(pitch) - Y * sin(pitch);
        float roll = .24f * smoothstep(.3f, 2.f, t);
        body.r = impact.r * cos(roll) + body.up() * sin(roll);
    }

    void crash(Frame surface, float wall) {
        state = State::Crashed;
        elapsed = v = 0;
        side = wall;
        impact = surface;
        initialRotation = quat_cast(mat3(body.r, body.up(), -body.f));
        if (wall)
            cameraOffset = surface.at(-wall * 5, 3.8f, -6) - surface.p;
    }

    void wreck(float dt) {
        elapsed += dt;
        float t = clamp(elapsed / 1.35f, 0.f, 1.f);
        float ease = t * (2 - t);
        Frame end = impact.turned(side ? -side * 2.35f : 1.1f);
        quat rotation = slerp(initialRotation, quat_cast(mat3(-end.r, -end.up(), -end.f)), ease);
        body.r = rotation * vec3(1, 0, 0);
        body.f = rotation * vec3(0, 0, -1);
        vec3 n = impact.up();
        float top = mix(.61f, .39f, smoothstep(0.f, .14f, elapsed));
        float clearance = abs(dot(n, body.r)) + 1.85f * abs(dot(n, body.f)) +
                          std::max(.61f * dot(n, body.up()), -top * dot(n, body.up()));
        float bounce = 1.65f * abs(sin(2 * piF * t)) * (1 - t);
        body.p = impact.at(-side * 3.2f * ease, clearance + bounce, side ? 5 * ease : 0) - body.up() * .61f;
    }

    void fall(const Course &track, float dt) {
        elapsed += dt;
        vec3 center = body.at(0, .65f);
        velocity -= Y * (9.81f * dt);
        center += velocity * dt;
        v = length(velocity);
        body.f = normalize(body.f + body.up() * (dt * 1.25f));
        body.p = center - body.up() * .65f;
        if (velocity.y >= 0)
            return;

        // Intersect the lower road deck before the valley floor, including the loop's exit ramp.
        Frame ground;
        ground.p = {center.x, track.ground(center), center.z};
        for (size_t i = 1; i < track.path.size(); ++i) {
            Frame a = track.path[i - 1];
            if (!track.path[i].hasDeck() ||
                a.up().y < .15f || dot(velocity, a.up()) >= 0)
                continue;
            vec3 delta = center - a.p;
            float along = dot(delta, a.f), height = dot(delta, a.up());
            if (along < 0 || along > track.path[i].s - a.s || abs(dot(delta, a.r)) > 6 || height < -.25f ||
                height > .9f)
                continue;
            a.p = center - a.up() * height;
            crash(a, 0);
            return;
        }
        if (center.y <= ground.p.y + .9f) {
            if (track.water.depth(center) > 0)
                enterWater(track, velocity);
            else
                crash(ground, 0);
        }
    }

    void leaveRoad(const Course &track, const Frame &a) {
        body = pose(track);
        if (a.kind != 'O' && a.kind != 'Q' && a.up().y > .45f &&
            body.p.y > track.ground(body.p) + .15f)
            return launch(body, body.turned(-slip).f * gear);
        if (!followsTerrain(a.kind) && (body.p.y > .65f || a.up().y < .78f)) {
            velocity = body.turned(-slip).f * (gear * v) + a.up() * 1.8f;
            cameraOffset = normalize(vec3(a.r.x, 0, a.r.z)) * 13.f + Y * 3.f;
            state = State::Falling;
            return;
        }
        grass = true;
        body.p.y = track.ground(body.p);
        body.f = normalize(vec3(body.f.x, 0, body.f.z));
        body.r = cross(body.f, Y);
    }
    void offRoad(const Course &track, float dt, float gas, float brake, float steer) {
        v = clamp(v + dt * (gas * 7 - brake * 16 - 2.2f - .014f * v * v), 0.f, gear < 0 ? 10.f : 66.f);
        float turn = steering(steer, dt, .9f);
        body = body.turned(turn);
        traction(dt, turn, 10.f, brake);
        vec3 before = body.p;
        vec3 motion = body.turned(-slip).f * gear;
        vec3 next = before + motion * (v * dt);
        if (roof >= 0) {
            if (track.roofs[roof].contains(next)) {
                body.p = next;
                return;
            }
            launch(body, motion);
            return fly(track, dt);
        }
        next.y = track.ground(next);
        if (before.y - next.y > 1.f) {
            launch(body, motion);
            return fly(track, dt);
        }
        if ((track.sculpted || !track.tunnels.empty()) && !terrainContact(track, body, next, dt))
            return fly(track, dt);
        body.p = next;
        if (track.water.depth(body.p) > 0)
            return enterWater(track, motion);
        if (track.blocked(body, before)) {
            body.p = before;
            if (v >= 20)
                return crash(body, 1);
            v = 0;
            return;
        }
        if (body.p.y - before.y > v * dt * .55f || abs(body.p.x - track.center.x) > track.spacing * 129 ||
            abs(body.p.z - track.center.z) > track.spacing * 129) {
            body.p = before;
            v = 0;
        }
        for (auto &[prop, kind] : track.props) {
            if (kind == 'E')
                continue;
            vec3 d = body.p - prop.p;
            float width = kind == 'Z' ? 5.32f : kind == 'G' ? 17 : kind == 'Y' ? 9 : 2;
            float depth = kind == 'Z' ? 2.75f : kind == 'G' ? 8 : kind == 'Y' ? 9 : 2;
            if (abs(dot(d, prop.r)) > width || abs(dot(d, prop.f)) > depth)
                continue;
            if (v >= 20) {
                crash(body, dot(d, body.r) > 0 ? -1 : 1);
                return;
            }
            if (dot(motion, d) < 0) {
                body.p = before;
                v = 0;
            }
        }
        if (track.project(body.p, s, x, span)) {
            Frame road = track.sample(s);
            yaw = road.heading + std::atan2(dot(body.f, road.r), dot(body.f, road.f));
            grass = false;
        } else {
            vec3 forward = normalize(vec3(body.f.x, 0, body.f.z));
            float front = track.ground(body.p + forward), rear = track.ground(body.p - forward);
            // A vertical portal face isn't a slope: use the tangent on this side of the lip.
            float incline = abs(front - body.p.y) > 1 ? body.p.y - rear
                            : abs(rear - body.p.y) > 1 ? front - body.p.y
                                                      : (front - rear) * .5f;
            body.f = normalize(forward + Y * incline);
            body.r = normalize(cross(body.f, Y));
        }
    }
    void step(const Course &track, float dt, float gas, float brake, float steer) {
        if (state == State::Splash)
            return sink(dt);
        if (state == State::Falling)
            return fall(track, dt);
        if (state == State::Crashed)
            return wreck(dt);
        if (state == State::Finished || (v == 0 && gas == 0 && s == 0))
            return;
        time += dt;
        travel += gear * v * dt;
        if (jumping)
            return fly(track, dt);
        // Signed throttle requests a gear. Never reverse the car's momentum mid-roll.
        if (gas != 0 && v == 0)
            gear = sign(gas);
        if (gas * gear < 0)
            brake = 1;
        braking = brake > 0;
        gas = braking ? 0 : abs(gas);
        if (grass)
            return offRoad(track, dt, gas, brake, steer);
        auto limits = track.spans[span];
        Frame a = track.sample(s), b = track.sample(std::min(s + 1, limits.y));
        float grip = a.kind == 'I' ? .28f : a.kind == 'D' ? .76f : 1.f;
        float power = gear < 0 ? 7.f : 13.f;
        v = clamp(v + dt * (grip * (gas * power - brake * 24.f) - .0038f * v * v - 1.f - gear * 9.81f * a.f.y),
                  0.f, gear < 0 ? 10.f : 66.f);
        // Only driver input changes yaw. The surface supplies pitch and bank.
        float turn = steering(steer, dt, 1.12f);
        yaw += turn;
        float lateralGrip = a.kind == 'I' ? 3.1f : a.kind == 'D' ? 16.f :
                            a.kind == 'B' || a.kind == 'O' || a.kind == 'K' || a.kind == 'Q' ? 48.f : 33.f;
        traction(dt, turn, lateralGrip, brake);
        float angle = yaw - slip - a.heading;
        float curvature = (b.heading - a.heading) / std::max(.01f, b.s - a.s);
        float progress = gear * v * cos(angle) / (1 - x * curvature);
        float oldX = x;
        x += gear * v * sin(angle) * dt;
        bool inTunnel = a.kind == 'T' && abs(a.phase - .5f) * tileSize < Tunnel::length + 1;
        float wallLimit = guarded(a.kind) ? 4.76f : 4.94f;
        bool wallHit = (inTunnel || a.kind == 'P' || guarded(a.kind)) && abs(x) > wallLimit;
        if (a.kind == 'Z')
            for (auto &[obstacle, kind] : track.props) {
                if (kind != 'Z')
                    continue;
                vec3 delta = a.at(x, 0) - obstacle.p;
                float along = dot(delta, obstacle.f);
                if (abs(dot(delta, obstacle.r)) < 5.32f && abs(along) < 2.75f && along * progress <= 0) {
                    if (v < 20) {
                        v = 0;
                        s = clamp(s - sign(progress) * 1.5f, limits.x, limits.y);
                        return;
                    }
                    wallHit = true;
                    break;
                }
            }
        if (wallHit) {
            float wall = sign(x);
            if (v >= 20.f) {
                body = pose(track);
                a.p += a.r * x;
                crash(a, wall == 0 ? 1 : wall);
                return;
            }
            v = std::min(v, 4.f);
            if (a.kind != 'Z')
                x = wall * wallLimit;
        }
        if (abs(x) > (a.kind == 'Q' ? 7.5f : 6.f))
            return leaveRoad(track, a);
        float normalForce = progress * progress * dot(b.f - a.f, a.up()) + 9.81f * a.up().y;
        if ((a.kind == 'Q' && a.up().y < 0 && v < 19) ||
            (a.kind == 'O' && ((a.up().y < 0 && normalForce < 0) || (abs(a.f.y) > .8f && v < .5f))))
            return leaveRoad(track, a);
        float next = s + progress * dt;
        Frame ahead = track.sample(clamp(next, limits.x, limits.y));
        if (ahead.p.y - a.p.y > 1) {
            body = pose(track);
            return crash(body, 1);
        }
        bool terrain = track.sculpted && followsTerrain(a.kind) && followsTerrain(ahead.kind);
        bool edge = ahead.gap() || a.p.y - ahead.p.y > 1;
        if (terrain || edge || guarded(a.kind) || a.kind == 'H' || a.kind == 'j') {
            Frame car = a;
            car.p += a.r * oldX;
            if (terrain)
                track.alignToGround(car);
            car = car.turned(yaw - a.heading);
            if (terrain && !edge) {
                vec3 contact = ahead.p + ahead.r * x;
                contact.y = track.ground(contact) - turf;
                terrainContact(track, car, contact, dt);
            } else {
                // On smooth decks the change in tangent gives the required normal impulse.
                float bend = progress * dot(ahead.f - a.f, a.up());
                if (edge || (a.up().y > .45f && bend < -9.81f * a.up().y * dt))
                    launch(car, car.turned(-slip).f * gear);
            }
            if (jumping)
                return fly(track, dt);
        }
        float before = s;
        s = clamp(next, limits.x, limits.y);
        credit(track, before);
        if (span == 0 && next >= limits.y) {
            if (!missedRoute(track)) {
                state = State::Finished;
                return;
            }
            missedFinishUntil = time + 4;
        }
        if (next < limits.x || next > limits.y)
            leaveRoad(track, a);
    }
};
