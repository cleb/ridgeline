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
                    vec3 tint = mix(vec3(.16, .24, .044), vec3(.42, .35, .095), rand() * (1 - lush));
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
    for (int i = 0; i < 4400; i++) {
        float x = (rand() * 2 - 1) * (track.half.x + 410), z = (rand() * 2 - 1) * (track.half.z + 410);
        if (abs(x) > track.half.x + 140 || abs(z) > track.half.z + 140) {
            vec3 p = track.center + vec3(x, 0, z);
            p.y = track.ground(p);
            tree(p);
        }
    }
    for (auto &bore : track.tunnels)
        tunnel(b, bore);
    water(b, track.water);
    for (auto &[a, k] : track.props) {
        if (k == 'F') {
            tree(a.p);
        } else if (k == 'Y') {
            b.box(a, {0, 4, 0}, {16, 8, 16}, white);
            b.box(a, {0, 8, 0}, {18, .75, 18}, red);
            b.box(a, {0, 3, -8}, {12, 5, .2}, black);
            b.box(a, {0, 6.6, -8}, {12, 1, .3}, metal, 4);
        } else if (k == 'G') {
            for (int i = 0; i < 8; i++) {
                b.box(a, {0, .5f + i * .55f, i * 1.8f - 6}, {32, 1 + i * 1.1f, 1.8f}, i % 2 ? red : metal);
            }
            for (float x : {-15.f, 15.f})
                b.box(a, {x, 6, 6}, {.5, 12, .5}, metal);
            b.box(a, {0, 12, 0}, {34, .6, 16}, white);
        } else if (k == 'M') {
            b.box(a, {0, 22, 0}, {2, 44, 2}, white);
            for (int i = 0; i < 3; i++) {
                Frame blade = a;
                blade.p = a.at(0, 44, -2);
                blade.r = a.r * cos(i * 2 * piF / 3) + Y * sin(i * 2 * piF / 3);
                b.box(blade, {12, 0, 0}, {24, 1.2, .48}, white);
                b.box(blade, {23, 0, 0}, {2, 1.23, .51}, red);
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
        } else if (c.kind == 'Q') {
            // Subdivide the twisting deck to keep the centerline on the driving surface.
            auto point = [](const Frame &f, float x) {
                return Vertex{f.at(x, 0), f.up(), vec3(.067, .074, .081), 1};
            };
            for (int j = -6; j < 6; j++) {
                float l = j / 6.f, r = (j + 1) / 6.f;
                auto p0 = point(a, l * prevWidth), p1 = point(a, r * prevWidth), p2 = point(c, r * width),
                     p3 = point(c, l * width);
                b.mesh.insert(b.mesh.end(), {p0, p1, p2, p0, p2, p3});
            }
        } else
            b.quad(a.at(-prevWidth, 0), a.at(prevWidth, 0), c.at(width, 0), c.at(-width, 0),
                   vec3(.067, .074, .081), 1);
        if (a.p.y > .05f || c.p.y > .05f)
            b.quad(a.at(-prevWidth, -.48), a.at(prevWidth, -.48), c.at(width, -.48), c.at(-width, -.48),
                   vec3(.14, .16, .17));
        if (!loose && c.kind != 'Q' && int(a.s / 4) % 3 == 1)
            strip(-.07, .021, .07, .021, white);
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
            b.quad(a.at(d * (prevWidth - .68f), .035), a.at(d * prevWidth, .06), c.at(d * width, .06),
                   c.at(d * (width - .68f), .035), int(a.s / 3) % 2 ? white : red);
            b.quad(a.at(d * prevWidth, .06), a.at(d * prevWidth, -.48), c.at(d * width, -.48),
                   c.at(d * width, .06), metal);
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
        if (c.separate || (c.kind == 'J' && c.phase > .375f && c.phase <= .625f))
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
    for (auto &post : track.supports)
        b.box(post.frame, vec3(0), post.half * 2.f, metal);
    int gates = track.path.empty() || track.path.front().kind != 'A' ? 0 : track.closed ? 1 : 2;
    for (int i = 0; i < gates; i++) {
        Frame a = i ? track.sample(track.length()) : track.path.front();
        if (track.sculpted && followsTerrain(a.kind))
            track.alignToGround(a);
        for (float d : {-1.f, 1.f}) {
            b.box(a, {d * 6.5f, 3, 0}, {.55, 8, .65}, black);
            b.box(a, {d * 6.19f, 3, 0}, {.09, 5, .33}, red, 5);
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

void vehicle(Builder &b, Frame a, float travel, bool braking) {
    vec3 paint(.92, .122, .014), glass(.012, .031, .042);
    struct Slice {
        float z, w, shoulder, roof, top;
    };
    Slice profile[] = {{-2.22, .91, .77, .81, .8}, {-2.03, 1.02, .86, .84, .89}, {-1.4, 1.04, .91, .79, .98},
                       {-.63, 1, .86, .7, 1.29},   {.16, .99, .84, .7, 1.32},    {1.07, 1.02, .82, .83, .84},
                       {1.58, 1, .78, .82, .75},   {2.09, .93, .56, .78, .57},   {2.22, .82, .44, .69, .46}};
    auto ring = [&](Slice s, float d) {
        auto p = [&](float x, float y) { return a.at(d * x, y, s.z); };
        return std::vector<vec3>{p(0, .16),
                                 p(s.w - .11f, .16),
                                 p(s.w, .33),
                                 p(s.w, s.shoulder - .077f),
                                 p(s.w - .08f, s.shoulder),
                                 p(s.roof, s.top),
                                 p(0, s.top + .027f)};
    };
    for (float d : {-1.f, 1.f}) {
        auto last = ring(profile[0], d);
        for (int i = 1; i < 9; i++) {
            auto next = ring(profile[i], d);
            for (int j = 0; j < 6; j++) {
                bool window = (j == 4 && i >= 3 && i <= 5) || (j == 5 && (i == 3 || i == 5));
                b.quad(last[j], last[j + 1], next[j + 1], next[j],
                       window  ? glass
                       : j < 1 ? black
                               : paint,
                       window ? 4 : 3);
                if (i == 1 || i == 8) {
                    auto &end = i == 1 ? last : next;
                    b.tri(end[j], end[j + 1], a.at(.32f * d, .38f, i == 1 ? -2.22f : 2.22f), paint, 3);
                }
            }
            last = next;
        }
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
                band(.24, 1.069, .065, 1.071, i % 4 ? black : metal);
                b.tri(wheel(i, .065, 1.071), wheel(i + 1, .065, 1.071), wheel(i, 0, 1.071), metal);
            }
        }
        b.box(a, {d * 1.08f, .91, .56}, {.28, .12, .23}, black, 3);
        b.box(a, {d * .63f, .91, -1.99}, {.053, .24, .17}, black);
        b.box(a, {d * .96f, 1.02, -2}, {.034, .14, .37}, black);
        b.box(a, {d * .63f, .65, -2.257}, {.54, .105, .041}, {braking ? 3.f : .59f, .002, .001}, 5);
        b.box(a, {d * .71f, .515, 2.102}, {.33, .051, .06}, white, 5);
        b.box(a, {d * .69f, .28, -2.255}, {.26, .13, .11}, metal);
        b.box(a, {d * .69f, .28, -2.315}, {.22, .09, .01}, black);
        b.box(a, {d * 1.01f, .2, 0}, {.09, .11, 2.22}, black);
    }
    b.box(a, {0, 1.03, -2}, {1.94, .053, .29}, black, 3);
    b.box(a, {0, .48, -2.217}, {.73, .64, .008}, paint, 3);
    b.box(a, {0, .422, -2.23}, {.5, .145, .027}, black);
    for (int i = -1; i <= 1; i++)
        b.box(a, {i * .077f, .424, -2.25}, {.047, .069, .014}, white);
    b.box(a, {0, .65, -2.23}, {1.85, .19, .041}, black);
    b.box(a, {0, .66, -2.257}, {.82, .029, .02}, red, 5);
    b.box(a, {0, .255, -2.22}, {1.85, .19, .05}, black);
    for (int i = -3; i <= 3; i++)
        b.box(a, {i * .145f, .193, -2.22}, {.027, .16, .19}, black);
    for (int i = 0; i < 5; i++)
        b.box(a, {0, .949f + i * .028f, -1.89f + i * .12f}, {1.27, .039, .08}, black);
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
