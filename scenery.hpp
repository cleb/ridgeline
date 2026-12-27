#pragma once
#include "course.hpp"
#include "renderer.hpp"
#include <random>
#include <deque>

struct Builder {
    Mesh mesh;
    void tri(vec3 a, vec3 b, vec3 c, vec3 color, float mat = 0) {
        vec3 n = normalize(cross(b - a, c - a));
        for (vec3 p : {a, b, c})
            mesh.push_back({p, n, color, mat});
    }
    void quad(vec3 a, vec3 b, vec3 c, vec3 d, vec3 color, float mat = 0) {
        tri(a, b, c, color, mat);
        tri(a, c, d, color, mat);
    }
    // Split along the terrain grid and its diagonals before lifting each face.
    // A wide road triangle could otherwise cut through a ridge between its vertices.
    void drape(const Course &track, Vertex a, Vertex b, Vertex c) {
        for (vec3 axis : {vec3(1, 0, 0), vec3(0, 0, 1), vec3(1, 0, -1)}) {
            float x = dot(a.p, axis), y = dot(b.p, axis), z = dot(c.p, axis);
            float cut = (floor((std::min({x, y, z}) + .001f) / Terrain::step) + 1) * Terrain::step;
            if (cut >= std::max({x, y, z}) - .001f)
                continue;
            // Rotate the lone vertex on one side of the cut to the front.
            if ((x < cut) == (y < cut)) {
                std::swap(a, c);
                std::swap(b, c);
            } else if ((x < cut) == (z < cut)) {
                std::swap(a, b);
                std::swap(b, c);
            }
            auto split = [&](Vertex v) {
                float t = (cut - dot(a.p, axis)) / dot(v.p - a.p, axis);
                return Vertex{mix(a.p, v.p, t), a.n, mix(a.color, v.color, t), a.mat};
            };
            auto d = split(b), e = split(c);
            drape(track, a, d, e);
            drape(track, d, b, c);
            drape(track, d, c, e);
            return;
        }
        for (auto v : {&a, &b, &c})
            v->p.y += track.ground(v->p) - turf;
        vec3 n = cross(b.p - a.p, c.p - a.p);
        if (dot(n, n) < 1e-14f)
            return;
        a.n = b.n = c.n = normalize(n) * (dot(n, a.n) < 0 ? -1.f : 1.f);
        mesh.insert(mesh.end(), {a, b, c});
    }
    void box(Frame a, vec3 pos, vec3 size, vec3 color, float mat = 0) {
        vec3 v[8];
        for (int i = 0; i < 8; i++) {
            auto q = pos + size * vec3(i & 1 ? .5f : -.5f, i & 2 ? .5f : -.5f, i & 4 ? .5f : -.5f);
            v[i] = a.at(q.x, q.y, q.z);
        }
        for (int i : {0, 7})
            for (int j : {1, 2, 4}) {
                int k = j == 4 ? 1 : j * 2;
                quad(v[i], v[i ^ j], v[i ^ j ^ k], v[i ^ k], color, mat);
            }
    }
    void beam(vec3 start, vec3 end, float width, vec3 color) {
        Frame axis;
        axis.p = (start + end) * .5f;
        axis.f = normalize(end - start);
        axis.r = normalize(cross(axis.f, abs(axis.f.y) > .98f ? vec3(1, 0, 0) : Y));
        box(axis, {}, {width, width, distance(start, end)}, color);
    }
};
const vec3 black(.009, .012, .016), metal(.29, .33, .36), white(.84, .84, .78), red(.73, .034, .009);

bool visibleReflection(const Course &track, const mat4 &vp) {
    for (vec3 p : track.reflectors) {
        int outside = 15;
        for (float x : {-68.f, 68.f})
            for (float z : {-68.f, 68.f}) {
                vec4 q = vp * vec4(p + vec3(x, 0, z), 1);
                outside &=
                    (q.x < -q.w ? 1 : 0) | (q.x > q.w ? 2 : 0) | (q.y < -q.w ? 4 : 0) | (q.y > q.w ? 8 : 0);
            }
        if (!outside)
            return true;
    }
    return false;
}

struct TireTrails {
    struct Mark {
        vec3 center, right;
        float distance;
    };
    struct Segment {
        Mark a, b;
    };
    std::deque<Segment> tracks;
    Mark previous[2]{};
    bool touching[2]{};
    void record(const Course &course, const Race &race) {
        if (race.state != State::Driving || race.grass || race.jumping || course.sample(race.s).kind != 'D') {
            touching[0] = touching[1] = false;
            return;
        }
        Frame car = race.pose(course);
        for (int i = 0; i < 2; i++) {
            vec3 wheel = car.at(i ? .93f : -.93f, .014f, -1.39f);
            Frame road = course.sample(race.s);
            float along = race.s + dot(wheel - road.p, road.f);
            road = course.sample(clamp(along, course.spans[race.span].x, course.spans[race.span].y));
            if (road.kind != 'D' || abs(dot(wheel - road.p, road.r)) > 5.8f) {
                touching[i] = false;
                continue;
            }
            if (course.sculpted)
                wheel.y = course.ground(wheel) - turf + .014f;
            Mark current{wheel, car.r, race.travel};
            if (touching[i]) {
                float spacing = distance(previous[i].center, wheel);
                if (spacing < .46f)
                    continue;
                if (spacing < 2.f)
                    tracks.push_back({previous[i], current});
                if (tracks.size() > 2500)
                    tracks.pop_front();
            }
            previous[i] = current;
            touching[i] = true;
        }
    }
    void draw(Builder &builder, vec3 eye) const {
        auto vertex = [](Mark m, float side) {
            return Vertex{m.center + m.right * (side * .166f), Y, {side, m.distance, 0}, 13};
        };
        for (auto &[a, b] : tracks) {
            if (distance(eye, a.center) > 140)
                continue;
            auto l = vertex(a, -1), r = vertex(a, 1), L = vertex(b, -1), R = vertex(b, 1);
            builder.mesh.insert(builder.mesh.end(), {l, r, R, l, R, L});
        }
    }
};

void spray(Mesh &mesh, const Race &race, vec3 eye, vec3 target) {
    float t = race.elapsed;
    if (t >= 2.8f)
        return;
    vec3 f = normalize(target - eye), right = normalize(cross(f, Y)), up = cross(right, f);
    std::mt19937 random(87);
    auto rand = [&]() { return std::generate_canonical<float, 20>(random); };
    for (int i = 0; i < 480; i++) {
        float angle = rand() * 2 * piF;
        float delay = rand() * .53f, age = t - delay;
        float height = rand(), speed = rand(), seed = rand();
        if (age < 0)
            continue;
        float y = .06f + age * ((4 + height * 6) * sqrt(race.side) - 5.9f * age);
        if (y < 0)
            continue;
        vec3 direction = race.impact.r * cos(angle) + race.impact.f * sin(angle);
        vec3 p = race.impact.p + race.velocity * (1 - exp(-delay * 2.6f)) +
                 direction * (.7f + age * (1 + speed * 4) * race.side) + Y * y;
        float radius = (i % 4 == 0 ? .31f : .052f) * (.45f + seed) * (1 + .55f * age);
        for (int j : {0, 1, 2, 2, 1, 3}) {
            float x = j & 1 ? 1 : -1, y = j & 2 ? 1 : -1;
            mesh.push_back({p + radius * (x * right + y * up * 1.65f),
                            {x, y, 0},
                            {.9f * exp(-age * .8f), seed, seed * 14},
                            14});
        }
    }
}

struct Dust {
    struct Puff {
        vec3 p, velocity;
        float age, seed;
    };
    std::vector<Puff> puffs;
    float emission = 0;
    std::mt19937 generator{931};
    void update(float dt, const Frame &car, float speed) {
        for (auto &p : puffs) {
            p.age += dt;
            p.p += p.velocity * dt;
            p.velocity *= exp(-dt * 2.45f);
        }
        std::erase_if(puffs, [](const Puff &p) { return p.age > 1.45f; });
        emission += speed * dt * 1.6f;
        auto random = [&]() { return std::generate_canonical<float, 20>(generator); };
        while (emission >= 1) {
            emission -= 1;
            for (float side : {-1.f, 1.f}) {
                vec3 velocity = car.r * (side * (2 + random() * 4.5f)) + Y * (3 + random() * 3.8f) +
                                car.f * (speed * .56f);
                float age = emission / (speed * 1.6f);
                puffs.push_back(
                    {car.at(side, .24f, -1.56f) + (velocity - car.f * speed) * age, velocity, age, random()});
            }
        }
    }
    Mesh draw(vec3 eye, vec3 target, vec3 up) const {
        Mesh mesh;
        vec3 f = normalize(target - eye), r = normalize(cross(f, up));
        up = cross(r, f);
        for (auto &p : puffs) {
            float size = .46f + p.age * (2.3f + p.seed);
            float alpha =
                .49f * (1 - smoothstep(.12f, 1.45f, p.age)) * smoothstep(.4f, 2.f, distance(p.p, eye));
            for (int j : {0, 1, 2, 2, 1, 3}) {
                float x = j & 1 ? 1 : -1, y = j & 2 ? 1 : -1;
                mesh.push_back({p.p + (x * r + y * up) * size, {x, y, 0}, {alpha, p.seed, 17 * p.seed}, 12});
            }
        }
        return mesh;
    }
};

void tunnel(Builder &b, const Tunnel &t) {
    const auto &a = t.axis;
    constexpr float end = Tunnel::length;
    auto rock = [&](float x, float z) { return a.at(x, t.roof(x, z), z); };
    vec3 concrete(.26, .26, .24);
    // The embankment sits above an open bore; the valley floor remains underneath.
    for (int x = -60; x < 60; x += 3)
        for (int z = -56; z < 56; z += 4)
            b.quad(rock(x, z), rock(x + 3, z), rock(x + 3, z + 4), rock(x, z + 4), {.112, .149, .059}, 2);
    auto arch = [&](int i, float z, float extra = 0.f) {
        float angle = piF * i / 24;
        return a.at((6 + extra) * cos(angle), 3.5f + (4.1f + extra) * sin(angle), z);
    };
    for (int i = 0; i < 24; i++) {
        b.quad(arch(i, -end), arch(i + 1, -end), arch(i + 1, end), arch(i, end), concrete, 10);
        for (float d : {-1.f, 1.f}) {
            float z = d * end;
            auto cap = [&](int j) { return a.at(6 * cos(piF * j / 24), 10.5f, z); };
            b.quad(arch(i, z), arch(i + 1, z), cap(i + 1), cap(i), concrete, 10);
            b.quad(arch(i, z), arch(i + 1, z), arch(i + 1, z + d), arch(i, z + d), concrete, 10);
            b.quad(arch(i, z + d), arch(i + 1, z + d), arch(i + 1, z + d, 1), arch(i, z + d, 1), white, 10);
            b.quad(arch(i, z + d, 1), arch(i + 1, z + d, 1), arch(i + 1, z, 1), arch(i, z, 1), metal, 10);
        }
    }
    for (float d : {-1.f, 1.f}) {
        b.box(a, {d * 6.5f, 1.65f, 0}, {1, 3.7f, 114}, concrete, 10);
        b.box(a, {d * 5.97f, 1.06f, 0}, {.09, .19, 112}, {.82, .33, .032});
        for (int z = -52; z <= 52; z += 8) {
            b.box(a, {d * 4.8f, 5.69f, z}, {.34, .25, 3.8}, black);
            b.box(a, {d * 4.74f, 5.54f, z}, {.28, .09, 3.55}, {1, .78, .48}, 5);
            b.box(a, {d * 5.91f, .53f, z}, {.12, .14, .32}, {1, .39, .04}, 5);
        }
        for (float face : {-end, end}) {
            auto foot = [&](float x) {
                return a.at(d * x, turf, face + sign(face) * 10 * smoothstep(10.f, 25.f, x));
            };
            for (int x = 6; x < 60; x += 3)
                b.quad(foot(x), foot(x + 3), rock(d * (x + 3), face), rock(d * x, face),
                       x < 12 ? concrete : vec3(.21, .173, .127), x < 12 ? 10 : 11);
            b.box(a, {d * 7.5f, 4.9f, face}, {1.45, 10.2, 1.4}, concrete, 10);
            for (int i = 0; i < 6; i++)
                b.box(a, {d * 6.54f, .34f + i * .55f, face}, {1.05, .54, 2.04},
                      i % 2 ? black : vec3(.91, .56, .035));
        }
    }
    for (float z : {-end, end})
        b.box(a, {0, 10.25, z}, {23, .58, 1.8}, metal, 10);
}

void shoreline(Builder &b, vec3 start, vec3 end, vec3 wet) {
    float span = length(end - start);
    if (span < .01f)
        return;
    vec3 along = (end - start) / span, out = cross(along, Y);
    if (dot(out, wet - start) > 0)
        out = -out;
    auto edge = [&](float s, float inset, float y) { return start + along * s - out * inset + Y * y; };
    auto lip = [&](float s) {
        vec3 p = edge(s, 0, 0);
        float r = simplex(vec2(p.x, p.z) * .11f);
        return edge(s, .68f + r * .54f, .12f + .075f * r);
    };
    for (int i = 0; i < span; i++) {
        float next = std::min(span, i + 1.f);
        vec3 left = lip(i), right = lip(next);
        vec3 bank0 = edge(i, 0, .09f), bank1 = edge(next, 0, .09f);
        b.quad(edge(i, -1.8f, -.4f), edge(next, -1.8f, -.4f), bank1, bank0, {.12, .135, .053}, 2);
        b.quad(bank0, bank1, right, left, {.12, .135, .053}, 2);
        b.quad(left, right, edge(next, 1.9f, -.17f), edge(i, 1.9f, -.17f), {.21, .164, .095}, 11);
        if (simplex(vec2(left.x, left.z) * .21f) < .19f)
            continue;
        for (int j = 0; j < 7; j++) {
            float h = .42f + .34f * sin(i * 45.f + j * 27.f);
            vec3 root = mix(left, right, j / 7.f) - out * h - Y * .17f;
            b.tri(root - along * .065f, root + along * .065f, root + Y * (h + .26f) + along * (h - .37f),
                  {.14f + h * .09f, .17f + h * .11f, .041f});
        }
    }
}

void water(Builder &b, const WaterField &field) {
    if (field.field.empty())
        return;
    auto vertex = [&](int x, int z) { return Vertex{field.point(x, z), Y, {field.at(x, z), 0, 0}, 7}; };
    // Clip each triangle to the same zero contour used by vehicle contact.
    auto emit = [&](std::array<Vertex, 3> tri) {
        Vertex poly[4];
        int count = 0;
        vec3 ends[2], wet{};
        int crossings = 0;
        for (int i = 0; i < 3; i++) {
            Vertex a = tri[i], c = tri[(i + 1) % 3];
            if (a.color.x > 0) {
                poly[count++] = a;
                wet = a.p;
            }
            if ((a.color.x > 0) != (c.color.x > 0)) {
                vec3 p = mix(a.p, c.p, a.color.x / (a.color.x - c.color.x));
                ends[crossings++] = p;
                poly[count++] = {p, Y, {}, 7};
            }
        }
        if (crossings == 2)
            shoreline(b, ends[0], ends[1], wet);
        for (int i = 2; i < count; i++)
            b.mesh.insert(b.mesh.end(), {poly[0], poly[i - 1], poly[i]});
    };
    for (int z = 0; z < field.size - 1; z++)
        for (int x = 0; x < field.size - 1; x++) {
            auto a = vertex(x, z), c = vertex(x + 1, z + 1);
            emit({a, vertex(x + 1, z), c});
            emit({a, c, vertex(x, z + 1)});
        }
}

struct Meadow {
    vec3 center{};
    Mesh blades;
    void draw(Builder &b, const Course &track, vec3 eye) {
        if (blades.empty() || distance(eye, center) > 6) {
            center = floor(eye);
            rebuild(track);
        }
        b.mesh.insert(b.mesh.end(), blades.begin(), blades.end());
    }
    void rebuild(const Course &track) {
        // Anchor nearby grass to world cells and keep the road clear.
        constexpr int size = meadowSize, radius = size / 2;
        bool road[size][size]{};
        blades.clear();
        for (auto &f : track.path) {
            int x = int(floor(f.p.x - center.x)) + radius, z = int(floor(f.p.z - center.z)) + radius;
            for (int i = std::max(0, x - 8); i <= std::min(size - 1, x + 8); i++)
                for (int j = std::max(0, z - 8); j <= std::min(size - 1, z + 8); j++) {
                    vec2 d(center.x + i - radius + .5f - f.p.x, center.z + j - radius + .5f - f.p.z);
                    if (dot(d, d) < 7.5f * 7.5f)
                        road[i][j] = true;
                }
        }
        for (int i = 0; i < size; ++i)
            for (int j = 0; j < size; ++j) {
                if (road[i][j])
                    continue;
                vec3 cell(center.x + i - radius, 0, center.z + j - radius);
                if (track.water.depth(cell) > -1.5f)
                    continue;
                float lush = .5f + .5f * simplex(vec2(cell.x, cell.z) * .19f);
                unsigned key = unsigned(int(cell.x)) * 73856093u ^ unsigned(int(cell.z)) * 19349663u;
                std::minstd_rand seed((key ^ (key >> 16)) * 0x7feb352du);
                auto rand = [&]() { return std::generate_canonical<float, 20>(seed); };
                for (int k = 0; k < grassClumpsPerCell; ++k) {
                    vec3 p = cell + vec3(rand(), 0, rand());
                    p.y = track.ground(p) - .025f;
                    float angle = piF * (k + rand()) / grassClumpsPerCell;
                    vec3 side = vec3(cos(angle), 0, sin(angle)) * (.42f + rand() * .32f);
                    float height = .18f + .225f * lush + .18f * rand();
                    vec3 tint = mix(vec3(.091, .175, .036), vec3(.31, .255, .074), rand() * (1 - lush));
                    float phase = rand() * 100;
                    for (int v : {0, 1, 2, 2, 1, 3}) {
                        float u = v & 1, y = v >> 1;
                        blades.push_back({p + side * (2 * u - 1) + Y * (height * y), {u, y, phase}, tint, 15});
                    }
                }
            }
    }
};

Mesh world(const Course &track) {
    Builder b;
    b.box({}, vec3(0), vec3(1000), white, -1);
    for (int i = -130; i < 130; i++)
        for (int j = -130; j < 130; j++) {
            vec3 a = track.vertex(i, j), c = track.vertex(i + 1, j + 1);
            vec3 grass = mix(vec3(.15, .195, .067), vec3(.096, .127, .079), smoothstep(0.f, 60.f, a.y));
            b.quad(a, track.vertex(i + 1, j), c, track.vertex(i, j + 1), grass, 2);
        }
    std::mt19937 gen(75);
    auto rand = [&]() { return std::generate_canonical<float, 20>(gen); };
    auto tree = [&](vec3 p) {
        float h = 6 + rand() * 16;
        vec3 green = vec3(.13, .24, .104) * (.57f + rand() * .78f);
        float phase = rand() * piF, width = h * (.2f + .13f * rand());
        for (int k = 0; k < 3; k++) {
            float a = phase + k * piF / 3;
            vec3 side = width * vec3(cos(a), 0, sin(a));
            for (int j : {0, 1, 2, 2, 1, 3}) {
                float u = j & 1, v = j >> 1;
                b.mesh.push_back({p + side * (u * 2 - 1) + Y * (v * h - 1.3f), {u, v, 0}, green, 6});
            }
        }
    };
    for (auto &bore : track.tunnels)
        for (int i = 0; i < 63; i++) {
            float x = (rand() * 2 - 1) * 54, z = (rand() * 2 - 1) * 47;
            if (abs(x) > 12 || abs(z) < 27)
                tree(bore.axis.at(x, bore.roof(x, z), z));
        }
    for (int i = 0; i < 6800; i++) {
        float x = (rand() * 2 - 1) * (track.half.x + 410), z = (rand() * 2 - 1) * (track.half.z + 410);
        if (abs(x) > track.half.x + 140 || abs(z) > track.half.z + 140) {
            vec3 p = track.center + vec3(x, 0, z);
            p.y = track.ground(p);
            if (p.y < 126 && simplex(vec2(x, z) * .009f) > -.62f)
                tree(p);
        }
    }
    for (auto &bore : track.tunnels)
        tunnel(b, bore);
    water(b, track.water);
    for (auto &roof : track.roofs)
        b.box(roof.base, roof.center, roof.size, roof.base.kind == 'Y' ? red : white);
    for (auto &[a, k] : track.props) {
        if (k == 'F') {
            tree(a.p);
        } else if (k == 'Y') {
            b.box(a, {0, 3.85, 0}, {16, 7.7, 16}, vec3(.45), 10);
            b.box(a, {0, 5.66, 0}, {16.4, .36, 16.4}, red);
            b.box(a, {0, 6.7, 0}, {16.05, 1.38, 16.05}, {.022, .067, .083}, 4);
            for (float side : {-1.f, 1.f}) {
                for (int j = -8; j <= 8; j += 2) {
                    b.box(a, {j, 6.68, side * 8.06f}, {.09, 1.68, .14}, metal);
                    b.box(a, {side * 8.06f, 6.68, j}, {.14, 1.68, .09}, metal);
                }
                for (float x : {-5.f, 0.f, 5.f}) {
                    b.box(a, {x, 2.46, side * 8.02f}, {4.64, 5, .18}, black);
                    for (int j = 0; j < 10; ++j)
                        b.box(a, {x, .24f + j * .47f, side * 8.13f}, {4.32, .435, .09},
                              j == 6 ? vec3(.047,.092,.105) : vec3(.21,.24,.26), j == 6 ? 4 : 0);
                    b.box(a, {x, 5.2, side * 8.1f}, {2.6, .09, .21}, white, 5);
                }
            }
        } else if (k == 'G') {
            b.box(a, {0, .17, 0}, {32, .55, 15}, metal, 10);
            for (int i = 0; i < 8; i++) {
                float z = i * 1.8f - 6, y = 1 + i * 1.1f;
                b.box(a, {0, y - .22f, z}, {32, .44, 1.8}, vec3(.29), 10);
                for (int j = -18; j <= 18; ++j) {
                    if (j % 10 == 0)
                        continue;
                    float x = j * .82f;
                    vec3 tint = (i + abs(j) / 5) % 5 == 0 ? white : vec3(.46, .025, .014);
                    b.box(a, {x, y + .27f, z}, {.68, .34, .62}, tint);
                    b.box(a, {x, y + .65f, z + .29f}, {.68, .6, .12}, tint);
                }
            }
            for (float x : {-15.f, -7.5f, 0.f, 7.5f, 15.f}) {
                b.box(a, {x, 6, 7.5}, {.3, 12, .3}, metal);
                b.beam(a.at(x, .3, -6.6), a.at(x, 8.5, 7.5), .34f, metal);
                b.beam(a.at(x, 8, 7.5), a.at(x, 11.8, -4), .18f, metal);
                b.box(a, {x, 11.55, 0}, {.22, .36, 16}, metal);
            }
            for (float side : {-1.f, 1.f}) {
                b.box(a, {side * 16, 11.85, 0}, {.29, .64, 16}, metal);
                b.box(a, {0, 11.62, side * 7.85f}, {34, .32, .24}, red);
                for (int i = 0; i < 8; ++i) {
                    float z = i * 1.8f - 6;
                    b.box(a, {side * 15.9f, 1.48f + i * 1.1f, z}, {.085, 1.3, .085}, metal);
                }
                b.beam(a.at(side * 15.9f, 2.1, -6), a.at(side * 15.9f, 9.8, 6.6), .09f, metal);
            }
        } else if (k == 'M') {
            auto rim = [&](int j, float h, float radius) {
                float angle = j * piF / 10;
                return a.at(radius * cos(angle), h, radius * sin(angle));
            };
            for (int j = 0; j < 20; ++j)
                b.quad(rim(j, -.4f, 1.38f), rim(j + 1, -.4f, 1.38f), rim(j + 1, 44, .69f),
                       rim(j, 44, .69f), white);
            b.box(a, {0, 44, .45}, {2.1, 2.25, 4.8}, white);
            b.box(a, {0, 45.27, 1.6}, {.32, .27, .32}, red, 5);
            for (int i = 0; i < 3; i++) {
                Frame blade = a;
                blade.p = a.at(0, 44, -2.25);
                blade.r = a.r * cos(i * 2 * piF / 3) + Y * sin(i * 2 * piF / 3);
                b.box(blade, {0, 0, 0}, {2, 2, 1.4}, white);
                b.quad(blade.at(0, -.34), blade.at(0, .34), blade.at(5, .68), blade.at(5, -1.07), white);
                b.quad(blade.at(5, -1.07), blade.at(5, .68), blade.at(21, .41), blade.at(21, -.12), white);
                b.quad(blade.at(21, -.12), blade.at(21, .41), blade.at(24, .42), blade.at(24, .18), red);
            }
        } else if (k == 'Z') {
            b.box(a, {0, .65, 0}, {8.5, 1.4, 1.25}, red);
            for (int i = -3; i <= 3; i += 2)
                b.box(a, {i, .65, 0}, {1, 1.41, 1.27}, white);
            b.box(a, {0, 1.41, 0}, {8.5, .11, 1.26}, black);
        }
    }
    auto deck = [](Builder &b, const Frame &a, const Frame &c) {
        auto strip = [&](float x, float y, float X, float Z, vec3 color, float mat = 0) {
            b.quad(a.at(x, y), a.at(X, Z), c.at(X, Z), c.at(x, y), color, mat);
        };
        bool loose = c.kind == 'D' || c.kind == 'I';
        float width = c.kind == 'Q' ? 6 + 1.5f * smoothstep(0.f, .12f, std::min(c.phase, 1 - c.phase)) : 6;
        float prevWidth =
            c.kind == 'Q' ? 6 + 1.5f * smoothstep(0.f, .12f, std::min(a.phase, 1 - a.phase)) : 6;
        if (loose) {
            // Interpolate lateral distance and arc length for continuous tire ruts on bends.
            for (auto [f, x] : {std::pair{a, -6.f}, {a, 6.f}, {c, 6.f}, {a, -6.f}, {c, 6.f}, {c, -6.f}})
                b.mesh.push_back({f.at(x, 0), f.up(), {x, f.s, 0}, c.kind == 'I' ? 8.f : 9.f});
        } else {
            // Carry arc length and lateral position through bends and terrain clipping.
            auto point = [](const Frame &f, float x) {
                return Vertex{f.at(x, 0), f.up(), {x, f.s, f.kind == 'Q' ? 1.f : 0.f}, 1};
            };
            int steps = c.kind == 'Q' ? 12 : 1;
            for (int j = 0; j < steps; j++) {
                float l = 2.f * j / steps - 1, r = 2.f * (j + 1) / steps - 1;
                auto p0 = point(a, l * prevWidth), p1 = point(a, r * prevWidth), p2 = point(c, r * width),
                     p3 = point(c, l * width);
                b.mesh.insert(b.mesh.end(), {p0, p1, p2, p0, p2, p3});
            }
        }
        if (a.p.y > .05f || c.p.y > .05f) {
            b.quad(a.at(-prevWidth, -.48), a.at(prevWidth, -.48), c.at(width, -.48), c.at(-width, -.48),
                   vec3(.16, .18, .2), 10);
            if (!followsTerrain(c.kind)) {
                for (float x : {-4.f, -1.5f, 1.5f, 4.f}) {
                    strip(x, -.48f, x, -1.03f, vec3(.076, .093, .117));
                    strip(x - .16f, -1.03f, x + .16f, -1.03f, metal);
                }
                if (int(a.s / 5) != int(c.s / 5))
                    b.box(a, {0, -.74, 0}, {11.92, .48, .19}, vec3(.084, .1, .124));
            }
        }
        for (float d : {-1.f, 1.f}) {
            if (loose) {
                if (c.kind == 'D') {
                    auto shoulder = [d](const Frame &f, float edge) {
                        vec3 p = f.at(d * 6, 0);
                        float spread = .88f + .55f * simplex(vec2(p.x, p.z) * .38f);
                        float x = d * (6 + edge * spread);
                        return Vertex{f.at(x, edge * (turf + .01f)), f.up(), {x, f.s, edge}, 9};
                    };
                    auto l = shoulder(a, 0), r = shoulder(a, 1), L = shoulder(c, 0), R = shoulder(c, 1);
                    b.mesh.insert(b.mesh.end(), {l, r, R, l, R, L});
                }
                if (int(a.s / 16) != int(c.s / 16)) {
                    b.box(a, {6.45f * d, .38f, 0}, {.13, .96, .13},
                          c.kind == 'D' ? white : vec3(.035, .19, .48));
                    b.box(a, {6.45f * d, .77f, 0}, {.14, .13, .14}, {1, .3, .04}, 5);
                }
                continue;
            }
            strip(d * 5, .018, d * 5.15f, .018, white);
            auto curb = [&](const Frame &f, float span, float edge) {
                return Vertex{f.at(d * (span - .68f + edge * .68f), .028f + .05f * edge),
                              f.up(), {edge, f.s, 0}, 16};
            };
            auto l = curb(a, prevWidth, 0), r = curb(a, prevWidth, 1);
            auto L = curb(c, width, 0), R = curb(c, width, 1);
            b.mesh.insert(b.mesh.end(), {l, r, R, l, R, L});
            b.quad(a.at(d * prevWidth, .06), a.at(d * prevWidth, -.48), c.at(d * width, -.48),
                   c.at(d * width, .06), metal);
            if (a.p.y > 1 && c.p.y > 1 && !followsTerrain(c.kind)) {
                strip(d * 5.86f, -.49f, d * 5.86f, -.94f, vec3(.085, .105, .13));
                strip(d * 6, -.77f, d * 6, -.87f, vec3(.93, .29, .038));
                if (int(a.s / 6) != int(c.s / 6))
                    b.box(a, {d * 5.94f, -.56, 0}, {.16, .95, .16}, metal);
            }
            if (guarded(c.kind)) {
                float inner = d * 5.76f, outer = d * 6;
                strip(inner, .48f, inner, .91f, metal, 4);
                strip(outer, .48f, outer, .91f, metal, 4);
                strip(inner, .91f, outer, .91f, white);
                strip(inner, .74f, d * 5.73f, .78f, white);
                if (int(a.s / 5) != int(c.s / 5)) {
                    b.box(a, {d * 5.88f, .52f, 0}, {.17f, 1.04f, .18f}, metal);
                    b.box(a, {d * 5.88f, 1.02f, 0}, {.2f, .13f, .2f}, {1, .32, .04}, 5);
                }
            }
            if (c.kind == 'Q') {
                strip(.15f * d, .03, .25f * d, .03, {.06, .85, .65}, 5);
                if (int(a.s / 8) != int(c.s / 8))
                    b.quad(a.at(d * 1.45f, .045), a.at(d * 1.9f, .045), c.at(d * .5f, .045),
                           c.at(d * .1f, .045), white);
            }
            if (c.kind == 'P') {
                for (int j = 0; j < 8; j++) {
                    float t = j * piF / 16, u = (j + 1) * piF / 16;
                    strip(d * (5 + 4 * sin(t)), 4 * (1 - cos(t)), d * (5 + 4 * sin(u)), 4 * (1 - cos(u)),
                          j == 7 ? red : metal);
                }
            }
            if (c.kind == 'B' && (a.r.y + c.r.y) * d > 0) {
                vec3 low = a.at(d * 6, -.48f), high = c.at(d * 6, -.48f);
                vec3 foot = low, nextFoot = high;
                foot.y = nextFoot.y = turf;
                b.quad(low, high, nextFoot, foot, {.24, .24, .22}, 10);
            }
        }
    };
    Builder flat;
    for (size_t i = 1; i < track.path.size(); i++) {
        Frame a = track.path[i - 1], c = track.path[i];
        if (!c.hasDeck())
            continue;
        if (!track.sculpted || !followsTerrain(c.kind)) {
            deck(b, a, c);
            continue;
        }
        for (auto f : {&a, &c}) {
            f->p.y = f->f.y = 0;
            f->f = normalize(f->f);
            f->r = cross(f->f, Y);
        }
        flat.mesh.clear();
        deck(flat, a, c);
        for (size_t j = 0; j < flat.mesh.size(); j += 3)
            b.drape(track, flat.mesh[j], flat.mesh[j + 1], flat.mesh[j + 2]);
    }
    for (auto &post : track.supports) {
        b.box(post.frame, vec3(0), post.half * 2.f, vec3(.32), 10);
        b.box(post.frame, {0, post.half.y - .37f, 0}, {1.34, .63, 1.48}, metal);
        b.box(post.frame, {0, post.half.y - .92f, 0}, {.86, .29, 1.22}, {.86, .32, .048});
    }
    int gates = track.path.empty() || track.path.front().kind != 'A' ? 0 : track.closed ? 1 : 2;
    for (int i = 0; i < gates; i++) {
        Frame a = i ? track.sample(track.length()) : track.path.front();
        if (track.sculpted && followsTerrain(a.kind))
            track.alignToGround(a);
        for (float d : {-1.f, 1.f}) {
            for (float z : {-.33f, .33f})
                b.box(a, {d * 6.5f, 3, z}, {.23, 8, .19}, metal);
            for (int j = 0; j < 8; ++j) {
                float z = j % 2 ? .33f : -.33f;
                b.beam(a.at(d * 6.5f, j * .8f, z), a.at(d * 6.5f, (j + 1) * .8f, -z), .112, metal);
            }
            b.box(a, {d * 6.5f, .54, 0}, {.66, 1.38, 1.02}, black);
            for (int j = 0; j < 3; ++j)
                b.box(a, {d * 6.5f, .43f + j * .27f, 0}, {.69, .12, 1.04}, {1, .32, .045});
            b.box(a, {d * 6.36f, 4.12, 0}, {.26, 2.06, .84}, black);
            for (int j = 0; j < 5; ++j)
                b.box(a, {d * 6.215f, 3.42f + j * .35f, 0}, {.05, .21, .58}, {.06, .97, .48}, 5);
        }
        b.box(a, {0, 6.6, 0}, {13.6, 1.1, .6}, black);
        for (int j = 0; j < 24; j++)
            for (int k = 0; k < 2; k++) {
                vec3 color = (j + k) % 2 ? black : white;
                b.box(a, {j * .5f - 5.75f, 6.35f + k * .5f, 0}, {.5, .5, .63}, color);
                b.box(a, {j * .5f - 5.75f, .012f, (i ? -1 : 1) * (.25f + k * .5f)}, {.5, .024, .5}, color);
            }
    }
    return std::move(b.mesh);
}

void contactShadow(Mesh &mesh, const Frame &car) {
    for (int i : {0, 1, 2, 2, 1, 3}) {
        float x = i & 1 ? 1 : -1, z = i & 2 ? 1 : -1;
        mesh.push_back({car.at(x * 1.68f, .04f, z * 2.78f), {x, z, 0}, {}, 17});
    }
}

void vehicle(Builder &b, Frame a, float travel, bool braking, vec3 paint = {.92, .122, .014}) {
    vec3 glass(.012, .031, .042);
    struct Slice {
        float z, w, shoulder, roof, top;
    };
    Slice profile[] = {{-2.22, .91, .77, .81, .8}, {-2.03, 1.02, .86, .78, .89}, {-1.4, 1.06, .94, .68, 1.01},
                       {-.63, 1, .86, .62, 1.29},   {.16, .99, .84, .63, 1.32},    {1.07, 1.02, .82, .83, .84},
                       {1.58, 1, .78, .82, .75},   {2.09, .93, .56, .78, .57},   {2.22, .82, .44, .69, .46}};
    auto ring = [&](Slice s, float d) {
        auto p = [&](float x, float y) { return a.at(d * x, y, s.z); };
        return std::array<vec3, 7>{p(0, .16),
                                 p(s.w - .11f, .16),
                                 p(s.w, .33),
                                 p(s.w, s.shoulder - .077f),
                                 p(s.w - .08f, s.shoulder),
                                 p(s.roof, s.top),
                                 p(0, s.top + .046f)};
    };
    for (float d : {-1.f, 1.f}) {
        std::array<std::array<vec3, 7>, 9> shell;
        for (int i = 0; i < 9; ++i)
            shell[i] = ring(profile[i], d);
        auto surface = [&](int i, int j, vec3 tint, float mat) {
            vec3 along = shell[std::min(i + 1, 8)][j] - shell[std::max(i - 1, 0)][j];
            vec3 across = shell[i][std::min(j + 1, 6)] - shell[i][std::max(0, j - 1)];
            if (j == 6)
                across = -d * a.r;
            return Vertex{shell[i][j], normalize(cross(across, along)) * d, tint, mat};
        };
        for (int i = 1; i < 9; i++) {
            for (int j = 0; j < 6; j++) {
                bool window = (j == 4 && i >= 3 && i <= 5) || (j == 5 && (i == 3 || i == 5));
                vec3 color = window ? glass : j < 1 ? black : paint;
                float mat = window ? 4 : 3;
                auto l = surface(i - 1, j, color, mat), r = surface(i - 1, j + 1, color, mat);
                auto L = surface(i, j, color, mat), R = surface(i, j + 1, color, mat);
                b.mesh.insert(b.mesh.end(), {l, r, R, l, R, L});
                if (i == 1 || i == 8) {
                    auto &end = shell[i == 1 ? 0 : 8];
                    b.tri(end[j], end[j + 1], a.at(.32f * d, .38f, i == 1 ? -2.22f : 2.22f), paint, 3);
                }
            }
        }
        b.beam(shell[2][5], shell[3][5], .048, paint);
        b.beam(shell[3][5], shell[4][5], .043, paint);
        b.beam(shell[4][5], shell[5][5], .052, paint);
        b.beam(shell[3][4], shell[3][5], .065, black);
        for (float z : {-1.39f, 1.39f}) {
            auto wheel = [&](int i, float r, float x) {
                float theta = i * piF / 16 - travel / .363f;
                return a.at(d * x, .365f + r * cos(theta), z + r * sin(theta));
            };
            for (int i = 0; i < 32; i++) {
                auto band = [&](float r, float x, float R, float X, vec3 col) {
                    b.quad(wheel(i, r, x), wheel(i + 1, r, x), wheel(i + 1, R, X), wheel(i, R, X), col);
                };
                band(.363, .76, .363, 1.035, black);
                band(.363, 1.035, .331, 1.067, black);
                band(.331, 1.067, .264, 1.067, black);
                band(.264, 1.067, .24, 1.069, metal);
                band(.24, 1.069, .065, 1.071, i % 4 ? vec3(.039,.047,.054) : metal);
                b.tri(wheel(i, .065, 1.071), wheel(i + 1, .065, 1.071), wheel(i, 0, 1.071), paint);
            }
        }
        b.box(a, {d * 1.08f, .91, .56}, {.28, .12, .23}, black, 3);
        b.beam(a.at(d * .61f, .82, -1.92), a.at(d * .68f, 1.07, -2.11), .064, black);
        b.box(a, {d * .99f, 1.065, -2.08}, {.034, .16, .39}, paint, 3);
        b.box(a, {d * .66f, .642, -2.252}, {.5, .16, .038}, {.085, .002, .002}, 4);
        vec3 lamp = braking ? vec3(3, .092, .012) : vec3(.52, .006, .001);
        for (int j = 0; j < 9; ++j) {
            float x = .446f + j * .052f;
            b.box(a, {d * x, .686f + .004f * j, -2.277}, {.044, .028, .022}, lamp, 5);
            b.box(a, {d * x, .595f + .005f * j, -2.277}, {.044, .022, .022}, lamp, 5);
        }
        b.box(a, {d * .882f, .674, -2.277}, {.025, .097, .023}, lamp, 5);
        b.box(a, {d * .71f, .515, 2.102}, {.33, .051, .06}, white, 5);
        for (float x : {.63f, .803f}) {
            auto pipe = [&](int i, float radius, float z) {
                float angle = piF * i / 8;
                return a.at(d * x + radius * cos(angle), .285f + radius * sin(angle), z);
            };
            for (int j = 0; j < 16; ++j) {
                b.quad(pipe(j, .083, -2.23), pipe(j + 1, .083, -2.23), pipe(j + 1, .083, -2.31),
                       pipe(j, .083, -2.31), metal, 3);
                b.quad(pipe(j, .083, -2.31), pipe(j + 1, .083, -2.31), pipe(j + 1, .064, -2.31),
                       pipe(j, .064, -2.31), metal);
            }
        }
        b.box(a, {d * .71f, .438, -2.231}, {.34, .078, .036}, black);
        for (int j = 0; j < 6; ++j)
            b.box(a, {d * (.574f + j * .054f), .438, -2.254}, {.012, .069, .017}, metal);
        b.box(a, {d * 1.01f, .2, 0}, {.09, .11, 2.22}, black);
    }
    b.box(a, {0, 1.066, -2.08}, {1.98, .039, .32}, black, 3);
    b.box(a, {0, 1.086, -2.229}, {1.93, .048, .027}, black);
    b.box(a, {0, .48, -2.217}, {.73, .64, .008}, paint, 3);
    b.box(a, {0, .422, -2.23}, {.5, .145, .027}, black);
    for (int i = -1; i <= 1; i++)
        b.box(a, {i * .077f, .424, -2.25}, {.047, .069, .014}, white);
    b.box(a, {0, .65, -2.23}, {1.85, .19, .041}, black);
    b.box(a, {0, .684, -2.257}, {.82, .017, .02}, red, 5);
    if (braking)
        b.box(a, {0, 1.049, -2.25}, {.67, .035, .02}, {2, .025, .005}, 5);
    b.box(a, {0, .255, -2.22}, {1.85, .23, .075}, black);
    for (int i = -3; i <= 3; i++)
        b.box(a, {i * .145f, .193, -2.22}, {.018, .16, .24}, vec3(.044, .047, .055));
    for (int i = 0; i < 6; i++)
        b.box(a, {0, .957f + i * .021f, -1.96f + i * .105f}, {1.19, .025, .076}, black);
}

void crashEffects(Builder &b, const Race &race) {
    const Frame &car = race.body;
    float t = race.elapsed;
    float damage = smoothstep(0.f, .14f, t);
    for (auto &v : b.mesh) {
        vec3 local = v.p - car.p;
        float z = dot(local, car.f), x = dot(local, car.r), y = dot(local, car.up());
        float crush = damage * smoothstep(.48f, 2.2f, z + .38f * race.side * x);
        v.p -= car.f * (.96f * crush);
        v.p += car.up() * (.27f * crush * sin(z * 9 + x * 2) - damage * .66f * std::max(y - .81f, 0.f));
        v.p -= car.r * (race.side * crush * .46f);
        v.color *= 1 - .68f * crush;
        if (v.mat == 5)
            v.mat = 0;
    }
    if (t > 1.5f)
        return;
    const Frame &hit = race.impact;
    for (int i = 0; i < 84; ++i) {
        float speed = 2 + (i * 13 % 23) * .54f;
        float height = .38f + t * (2 + i % 11 - 10 * t);
        if (height < 0)
            continue;
        Frame shard = hit.turned(i * 2.4f + t * 7);
        shard.p = hit.at(race.side + t * speed * cos(i * 2.4f), height, t * speed * sin(i * 2.4f));
        if (i % 4)
            b.box(shard, {}, {.023, .028, .24}, {1, .26, .015}, 5);
        else
            b.box(shard, {}, {.18, .09, .32}, i % 8 ? black : red);
    }
}
