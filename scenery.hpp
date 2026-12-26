#pragma once
#include "course.hpp"
#include "renderer.hpp"
#include <random>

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
    for (int i = 0; i < 4400; i++) {
        float x = (rand() * 2 - 1) * (track.half.x + 410), z = (rand() * 2 - 1) * (track.half.z + 410);
        if (abs(x) > track.half.x + 140 || abs(z) > track.half.z + 140) {
            vec3 p = track.center + vec3(x, 0, z);
            p.y = track.ground(p);
            tree(p);
        }
    }
    for (auto &[a, k] : track.props) {
        if (k == 'F') {
            tree(a.p);
        } else if (k == 'W') {
            b.box(a, {0, -.11, 0}, {128, .14, 128}, {.018, .15, .26}, 4);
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
            b.box(a, {0, .7, 0}, {2, 1.4, 1.25}, red);
            b.box(a, {0, .91, 0}, {2.02, .32, 1.27}, white);
        }
    }
    for (size_t i = 1; i < track.path.size(); i++) {
        const Frame &a = track.path[i - 1], &c = track.path[i];
        if (c.separate || (c.kind == 'J' && c.phase > .375f && c.phase <= .625f))
            continue;
        auto strip = [&](float x, float y, float X, float Z, vec3 color, float mat = 0) {
            b.quad(a.at(x, y), a.at(X, Z), c.at(X, Z), c.at(x, y), color, mat);
        };
        vec3 asphalt = c.kind == 'D'   ? vec3(.32, .156, .058)
                       : c.kind == 'I' ? vec3(.39, .61, .76)
                                       : vec3(.067, .074, .081);
        strip(-6, 0, 6, 0, asphalt, c.kind == 'I' ? 3 : 1);
        if (a.p.y > .05f || c.p.y > .05f)
            strip(-6, -.48, 6, -.48, vec3(.14, .16, .17));
        if (c.kind == 'T')
            strip(-6, 6, 6, 6, metal);
        if (int(a.s / 4) % 3 == 1)
            strip(-.07, .021, .07, .021, white);
        for (float d : {-1.f, 1.f}) {
            strip(d * 5, .018, d * 5.15f, .018, white);
            strip(d * 5.32f, .035, d * 6, .06, int(a.s / 3) % 2 ? white : red);
            strip(d * 6, .06, d * 6, -.48, metal);
            if (c.kind == 'T') {
                strip(6 * d, 0, 6 * d, 6, metal);
                strip(5.98f * d, 3, 5.98f * d, 3.14f, {.2, .85, 1}, 5);
            }
            if (c.kind == 'P') {
                for (int j = 0; j < 8; j++) {
                    float t = j * piF / 16, u = (j + 1) * piF / 16;
                    strip(d * (5 + 4 * sin(t)), 4 * (1 - cos(t)), d * (5 + 4 * sin(u)), 4 * (1 - cos(u)),
                          j == 7 ? red : metal);
                }
            }
            if (a.p.y > 2 && a.up().y > .88f && int(a.s / 12) != int(c.s / 12) &&
                !(c.kind == 'U' && abs(c.phase - .5f) < .1f) && c.kind != 'Q') {
                Frame post;
                post.p = a.at(d * 4, -.4);
                float height = post.p.y + 1.4f;
                b.box(post, {0, -height * .5f, 0}, {.79, height, 1.15}, metal);
            }
        }
    }
    for (int i = 0; i < (track.closed ? 1 : 2); i++) {
        Frame a = i ? track.sample(track.length()) : track.path.front();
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
