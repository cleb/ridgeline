#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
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
    float s = 0, heading = 0;
    vec3 up() const { return cross(r, f); }
    vec3 at(float x, float y, float z = 0) const { return p + r * x + up() * y + f * z; }
    Frame turned(float angle) const {
        Frame result = *this;
        result.f = f * cos(angle) + r * sin(angle);
        result.r = r * cos(angle) - f * sin(angle);
        return result;
    }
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
                    b.heading += d * v;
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
        out.heading = mix(a.heading, b.heading, t);
        out.r = normalize(out.r - out.f * dot(out.r, out.f));
        return out;
    }
};
enum class State { Driving, Falling, Crashed, Finished };

struct Race {
    float s = 0, v = 0, x = 0, yaw = 0, time = 0;
    State state = State::Driving;
    Frame body, impact;
    vec3 velocity{}, cameraOffset{};
    quat initialRotation{1, 0, 0, 0};
    float elapsed = 0, side = 0;

    Frame pose(const Course &track) const {
        if (state == State::Falling || state == State::Crashed)
            return body;
        Frame road = track.sample(s);
        road.p += road.r * x;
        return road.turned(yaw - road.heading);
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
        ground.p = {center.x, -1.25f, center.z};
        for (size_t i = 1; i < track.path.size(); ++i) {
            Frame a = track.path[i - 1];
            if (a.up().y < .15f || dot(velocity, a.up()) >= 0)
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
        if (center.y <= ground.p.y + .9f)
            crash(ground, 0);
    }

    void step(const Course &track, float dt, float gas, float brake, float steer) {
        if (state == State::Falling)
            return fall(track, dt);
        if (state == State::Crashed)
            return wreck(dt);
        if (state == State::Finished || (v == 0 && gas == 0 && s == 0))
            return;
        time += dt;
        Frame a = track.sample(s), b = track.sample(s + 1);
        v = clamp(v + dt * (gas * 13.f - brake * 24.f - .0038f * v * v - 1.f - 9.81f * a.f.y), 0.f, 66.f);
        // Only driver input changes yaw. The surface supplies pitch and bank.
        yaw += steer * std::min(1.12f, std::max(.55f, v * .09f)) * dt;
        float angle = yaw - a.heading;
        float curvature = (b.heading - a.heading) / std::max(.01f, b.s - a.s);
        float progress = v * cos(angle) / (1 - x * curvature);
        x += v * sin(angle) * dt;
        float edge = 4.9f - 1.65f * abs(sin(angle));
        if (abs(x) >= edge) {
            float wall = sign(x);
            x = wall * edge;
            if (v >= 20.f) {
                body = pose(track);
                a.p += a.r * x;
                crash(a, wall);
                return;
            }
            if (wall * sin(angle) > 0) {
                v = progress = 0;
            }
        }
        float normalForce = progress * progress * dot(b.f - a.f, a.up()) + 9.81f * a.up().y;
        if ((a.up().y < 0 && normalForce < 0) || (abs(a.f.y) > .8f && v < .5f)) {
            body = pose(track);
            velocity = body.f * v + a.up() * 1.8f;
            cameraOffset = normalize(vec3(a.r.x, 0, a.r.z)) * 13.f + Y * 3.f;
            state = State::Falling;
            return;
        }
        s = clamp(s + progress * dt, 0.f, track.length());
        if (s >= track.length())
            state = State::Finished;
    }
};
