#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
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
const std::string demo = "SSSOSHRRSSSOSHRR";
struct Frame {
    vec3 p{}, f{0, 0, -1}, r{1, 0, 0};
    float s = 0;
    vec3 up() const { return cross(r, f); }
    vec3 at(float x, float y, float z = 0) const { return p + r * x + up() * y + f * z; }
};
struct Course {
    std::vector<Frame> path;
    std::vector<int> ends;
    bool closed;
    float length() const { return path.back().s; }
    explicit Course(const std::string &pieces) {
        path.emplace_back();
        for (char c : pieces) {
            Frame a = path.back();
            int count = c == 'O' ? 192 : c == 'S' ? 24 : 72;
            for (int i = 1; i <= count; i++) {
                float t = float(i) / count, u = 2 * piF * t;
                Frame b = a;
                if (c == 'S')
                    b.p = a.at(0, 0, 48 * t);
                if (c == 'H') {
                    b.p = a.at(0, 7 * (1 - cos(u)), 108 * t);
                    b.f = normalize(a.f * 108.f + Y * (14 * piF * sin(u)));
                }
                if (c == 'L' || c == 'R') {
                    float d = c == 'L' ? -1 : 1, v = u * .25f, bank = .31f * d * sin(u * .5f);
                    b.p = a.at(d * 68 * (1 - cos(v)), 0, 68 * sin(v));
                    b.f = a.f * cos(v) + a.r * (d * sin(v));
                    b.r = cross(b.f, Y) * cos(bank) - Y * sin(bank);
                }
                if (c == 'O') {
                    // Offset the exit by one road width so the loop never intersects itself.
                    b.p = a.at(15 * t * t * (3 - 2 * t), 19 * (1 - cos(u)), 19 * sin(u));
                    vec3 tangent = a.f * cos(u) + Y * sin(u);
                    b.f = normalize(tangent * (38 * piF) + a.r * (90 * t * (1 - t)));
                    b.r = normalize(cross(b.f, cross(a.r, tangent)));
                }
                if (i == count) {
                    b.f = c == 'L' ? -a.r : c == 'R' ? a.r : a.f;
                    b.r = cross(b.f, Y);
                    b.p.y = 0;
                }
                b.s = path.back().s + distance(b.p, path.back().p);
                path.push_back(b);
            }
            ends.push_back(int(path.size() - 1));
        }
        closed = length() > 1 && glm::length(path.back().p) < .1f && path.back().f.z < -.99f;
    }
    Frame sample(float s) const {
        auto it =
            std::lower_bound(path.begin(), path.end(), s, [](const Frame &a, float x) { return a.s < x; });
        if (it == path.begin())
            return path.front();
        if (it == path.end())
            return path.back();
        const Frame &a = it[-1], &b = *it;
        float t = (s - a.s) / (b.s - a.s);
        Frame out{mix(a.p, b.p, t), normalize(mix(a.f, b.f, t)), mix(a.r, b.r, t), s};
        out.r = normalize(out.r - out.f * dot(out.r, out.f));
        return out;
    }
};
struct Race {
    float s = 0, v = 0, x = 0, lateral = 0, time = 0;
    bool done = false, failed = false;
    void step(const Course &track, float dt, float gas, float brake, float steer) {
        if (done || failed || (v == 0 && gas == 0 && s == 0))
            return;
        time += dt;
        Frame a = track.sample(s), b = track.sample(s + 1);
        v = clamp(v + dt * (gas * 13.f - brake * 24.f - .0038f * v * v - 1.f - 9.81f * a.f.y), 0.f, 66.f);
        float drift = -.74f * dot(b.f - a.f, a.r) * v * v;
        lateral += dt * (steer * std::min(41.f, v * 2) + drift - 4.5f * lateral);
        x += lateral * dt;
        if (abs(x) > 4.85f) {
            x = sign(x) * 4.85f;
            v *= exp(-1.4f * dt);
            lateral = 0;
        }
        if (a.up().y < 0 && (v < 1 || v * v * dot(b.f - a.f, a.up()) + 9.81f * a.up().y < 0))
            failed = true;
        s = std::min(track.length(), s + v * dt);
        done = s >= track.length();
    }
};
