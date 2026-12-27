#pragma once
#include "course.hpp"

struct Driver {
    const char *name;
    const char *style;
    vec3 paint;
    float maxSpeed, cornerSpeed, steeringGain, mistakeChance;
};

inline constexpr Driver drivers[] = {
    {"Pip", "Rookie", {.04f, .65f, .23f}, 39, 21, 7, .15f},
    {"Juno", "Fast but reckless", {.7f, .05f, .88f}, 53, 29, 8, .22f},
    {"Vale", "Precise", {.02f, .43f, 1.f}, 51, 38, 9, .025f},
};

struct Opponent {
    const Driver *driver = nullptr;
    Race car;
    std::mt19937 random;
    int lastObstacle = -1;
    bool mistake = false, retired = false, collided = false;
    float stranded = 0;

    void reset(const Driver *choice, unsigned seed) {
        driver = choice;
        car = {};
        car.x = 3.2f;
        random.seed(seed);
        lastObstacle = -1;
        mistake = retired = collided = false;
        stranded = 0;
    }

    static bool touching(const Frame &a, const Frame &b) {
        vec3 delta = b.at(0, .67f) - a.at(0, .67f);
        if (dot(delta, delta) > 27)
            return false;
        // Separating axes of the two oriented chassis, including bank and pitch.
        auto radius = [](const Frame &car, vec3 axis) {
            return 1.04f * abs(dot(car.r, axis)) + .67f * abs(dot(car.up(), axis)) +
                   2.22f * abs(dot(car.f, axis));
        };
        auto separated = [&](vec3 axis) {
            return abs(dot(delta, axis)) > radius(a, axis) + radius(b, axis);
        };
        for (vec3 u : {a.r, a.up(), a.f}) {
            if (separated(u))
                return false;
            for (vec3 v : {b.r, b.up(), b.f})
                if (separated(cross(u, v)))
                    return false;
        }
        return !separated(b.r) && !separated(b.up()) && !separated(b.f);
    }

    void raceStep(const Course &track, Race &player, float dt, float gas, bool brake, float steer) {
        bool racing = player.state == State::Driving;
        player.step(track, dt, gas, brake, steer);
        if (!driver || (!racing && !collided) || !player.time)
            return;
        step(track, dt);
        if (retired || player.state != State::Driving || car.state != State::Driving)
            return;
        Frame a = player.pose(track), b = car.pose(track);
        if (!touching(a, b))
            return;
        collided = retired = true;
        player.body = a;
        car.body = b;
        player.jumping = car.jumping = false;
        float side = dot(b.p - a.p, a.r) >= 0 ? 1.f : -1.f;
        player.crash(a, side);
        car.crash(b, dot(a.r, b.r) >= 0 ? -side : side);
    }

    void step(const Course &track, float dt) {
        if (!driver || car.state == State::Finished)
            return;
        if (car.state != State::Driving) {
            retired = true;
            if (car.elapsed < 4)
                car.step(track, dt, 0, 0, 0);
            return;
        }
        if (retired)
            return;
        if (car.jumping || car.grass || car.span) {
            car.step(track, dt, 0, 0, 0);
            if (!car.jumping && (car.grass || car.span)) {
                stranded += dt;
                retired = stranded > 2;
            }
            return;
        }
        stranded = car.v < .5f && car.time > 1 ? stranded + dt : 0;
        if (stranded > 2) {
            retired = true;
            return;
        }
        Frame road = track.sample(car.s);
        // Roll once per obstacle, never per frame. Mistakes change the inputs, not the physics.
        if (road.kind == 'O' || road.kind == 'Q' || road.kind == 'Z' || road.kind == 'J') {
            auto end = std::lower_bound(track.ends.begin(), track.ends.end(), car.s,
                                        [&](int i, float s) { return track.path[i].s < s; });
            if (end != track.ends.end() && *end != lastObstacle) {
                lastObstacle = *end;
                mistake = std::bernoulli_distribution(driver->mistakeChance)(random);
            }
        } else {
            mistake = false;
        }

        float target = driver->maxSpeed;
        for (float ahead = 0; ahead <= 108; ahead += 12) {
            Frame next = track.sample(std::min(car.s + ahead, track.length()));
            float limit = driver->maxSpeed;
            switch (next.kind) {
            case 'H': case 'U': case 'L': limit = 22; break;
            case 'Z': limit = 18; break;
            case 'Q': limit = 34; break;
            case 'K': limit = 28; break;
            case 'B': case 'C': case 'r': case 'b': limit = driver->cornerSpeed; break;
            case 'D': limit = std::min(30.f, driver->cornerSpeed); break;
            case 'I': limit = 13; break;
            }
            float deceleration = road.kind == 'I' ? 5.f : 16.f;
            target = std::min(target, sqrt(limit * limit + 2 * deceleration * ahead));
        }
        float lane = 3.2f * (1 - smoothstep(55.f, 125.f, car.s));
        float desired = track.sample(std::min(car.s + car.v * .1f, track.length())).heading;
        desired += .05f * (lane - car.x);
        float gain = driver->steeringGain;
        if (road.kind == 'Z' && !mistake) {
            float phase = road.phase * tileSize * piF / 27;
            desired = road.heading + std::atan(-.39f * sin(phase)) - .11f * (car.x - 3.4f * cos(phase));
            gain = 12;
        }
        float steer = clamp((desired - car.yaw) * gain, -1.f, 1.f);
        if (mistake && (road.kind == 'O' || road.kind == 'Q'))
            steer = 0;
        if (mistake)
            target = road.kind == 'J' ? 16 : road.kind == 'Z' ? 25 : target;
        float throttle = car.s < 55 ? .9f : 1.f;
        car.step(track, dt, car.v < target ? throttle : 0, car.v > target + 1, steer);
        retired = car.state != State::Driving && car.state != State::Finished;
    }
};
