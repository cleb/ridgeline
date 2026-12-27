#include "scenery.hpp"
#include "opponent.hpp"
#include "workshop.hpp"
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#include <cstdio>
#include <filesystem>
#include <iostream>

namespace ui = ImGui;
int test() {
    Workshop editor;
    Layout loaded;
    if (!loaded.decode(editor.map.encode()) || loaded != editor.map || loaded.decode("RG1:") ||
        loaded.decode("S!"))
        return 1;
    if (!loaded.decode("SSSOSHRRSSSOSHRR") || !loaded.trace().closed)
        return 16;
    Course c(editor.map);
    if (!c.closed || c.spans.size() != 1)
        return 2;
    for (float s = 0; s < c.length(); s += .2f) {
        auto a = c.sample(s);
        if (!(length(a.up()) > .999f && distance(a.p, c.sample(s + .2f).p) < .201f))
            return 3;
    }
    Race slow;
    slow.s = c.path[c.ends[0]].s + 40 + 58;
    slow.v = 6;
    for (int i = 0; i < 120; i++)
        slow.step(c, 1.f / 120, 0, 0, 0);
    if (slow.state != State::Falling || slow.body.p.y > 35)
        return 4;
    for (int i = 0; i < 600; i++)
        slow.step(c, 1.f / 120, 1, 0, 1);
    if (slow.state != State::Crashed || slow.v != 0)
        return 5;
    Race straight;
    for (int i = 0; i < 1200; i++)
        straight.step(c, 1.f / 120, 1, 0, 0);
    if (straight.state != State::Falling && straight.state != State::Crashed)
        return 6;
    Race race;
    for (int i = 0; i < 12000 && race.state == State::Driving; i++) {
        float desired = c.sample(race.s + race.v * .1f).heading - .05f * race.x;
        float target = 66;
        for (float look : {0.f, 30.f, 65.f}) {
            char piece = c.sample(race.s + look).kind;
            if (piece == 'H' || piece == 'U')
                target = 22;
        }
        race.step(c, 1.f / 120, race.v < target, race.v > target + 1,
                  clamp((desired - race.yaw) * 9.f, -1.f, 1.f));
    }
    if (race.state != State::Finished || race.time > 60)
        return 7;
    Opponent rival;
    float priorTime = 120;
    for (Driver driver : drivers) {
        driver.mistakeChance = 0;
        rival.reset(&driver, 1);
        for (int i = 0; i < 12000 && rival.car.state == State::Driving; ++i)
            rival.step(c, 1.f / 120);
        if (rival.car.state != State::Finished || rival.car.time >= priorTime)
            return 79;
        priorTime = rival.car.time;
    }
    rival.reset(nullptr, 1);
    rival.step(c, 1.f / 120);
    if (rival.car.time || rival.retired)
        return 80;
    Race shortcut;
    shortcut.grass = true;
    shortcut.body = c.sample(c.length() - 8);
    shortcut.v = 20;
    for (int i = 0; i < 80; ++i)
        shortcut.step(c, 1.f / 120, 1, 0, 0);
    if (shortcut.state != State::Driving || shortcut.missedFinishUntil <= shortcut.time || shortcut.covered > 10)
        return 39;
    Layout straightMap;
    straightMap.put({8, 8}, {'A', 0});
    straightMap.put({8, 7}, {'S', 0});
    Course sprint(straightMap);
    Race player;
    rival.reset(&drivers[0], 1);
    rival.raceStep(sprint, player, 1.f / 120, 1, false, 0);
    if (rival.collided)
        return 82;
    player.jumping = true;
    player.body = rival.car.pose(sprint);
    player.body.p.y += 3;
    rival.raceStep(sprint, player, 1.f / 120, 0, false, 0);
    if (rival.collided)
        return 83;
    player = {};
    player.s = rival.car.s + 4.45f;
    player.x = rival.car.x;
    rival.car.v = 20;
    rival.raceStep(sprint, player, 1.f / 120, 0, false, 0);
    if (!rival.collided || player.state != State::Crashed || rival.car.state != State::Crashed)
        return 84;
    rival.raceStep(sprint, player, 1.f / 120, 0, false, 0);
    if (!player.elapsed || !rival.car.elapsed)
        return 85;
    Race backing;
    backing.s = backing.covered = backing.furthest = 40;
    backing.v = 8;
    backing.step(sprint, 1.f / 120, -1, 0, 0);
    if (!backing.braking || backing.s <= 40 || backing.v >= 8)
        return 70;
    for (int i = 0; i < 360; ++i)
        backing.step(sprint, 1.f / 120, -1, 0, 0);
    if (backing.gear != -1 || backing.s >= 25 || backing.v > 10 || backing.covered > 42)
        return 71;
    backing.step(sprint, 1.f / 120, -1, 0, 1);
    if (backing.yaw >= 0 || backing.braking)
        return 72;
    Race reverseStart;
    for (int i = 0; i < 240; ++i)
        reverseStart.step(sprint, 1.f / 120, -1, 0, 0);
    if (!reverseStart.grass || reverseStart.body.p.z < tileSize / 2 + 5 || reverseStart.covered != 0)
        return 73;
    for (int i = 0; i < 480; ++i)
        reverseStart.step(sprint, 1.f / 120, 1, 0, 0);
    if (reverseStart.gear != 1 || reverseStart.grass || reverseStart.s <= 0)
        return 74;
    for (bool grass : {false, true}) {
        Race parked;
        parked.s = 40;
        parked.grass = grass;
        parked.body = sprint.sample(parked.s);
        if (grass)
            parked.body.p = parked.body.at(12, turf);
        Frame start = parked.pose(sprint);
        for (int i = 0; i < 120; ++i)
            parked.step(sprint, 1.f / 120, 0, 1, 1);
        if (distance(start.f, parked.pose(sprint).f) > .001f)
            return 67;
        for (float forward : {8.f, 40.f}) {
            Race drop;
            drop.body = start;
            drop.body.p.y += .1f;
            drop.jumping = true;
            drop.velocity = start.f * forward - Y * 18.f;
            drop.v = length(drop.velocity);
            drop.step(sprint, 1.f / 120, 0, 0, 0);
            if (forward < 10 ? drop.state != State::Crashed
                             : drop.state != State::Driving || drop.jumping || drop.grass != grass ||
                                   abs(drop.v - forward) > .01f)
                return 68;
        }
    }
    Layout slope;
    auto center = Terrain::node(Layout::center({8, 8}));
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j)
            slope.terrain.set(center + ivec2(i, j), j * 10);
    Course downhill(slope);
    Race glide;
    glide.jumping = true;
    glide.body.p.y = turf + .02f;
    glide.velocity = {0, -28, -44};
    glide.v = length(glide.velocity);
    glide.step(downhill, 1.f / 120, 0, 0, 0);
    glide.step(downhill, 1.f / 120, 0, 0, 0);
    if (glide.state != State::Driving || !glide.grass || glide.jumping || glide.v < 50)
        return 69;
    Race detour;
    for (int i = 0; i < 360; ++i)
        detour.step(sprint, 1.f / 120, 1, 0, 0);
    Race repeat = detour;
    repeat.s = 0;
    for (int i = 0; i < 100; ++i)
        repeat.step(sprint, 1.f / 120, 1, 0, 0);
    if (repeat.covered != detour.covered)
        return 43;
    detour.grass = true;
    detour.body = sprint.sample(detour.s + 25);
    detour.body.p = detour.body.at(5.9f, turf);
    for (int i = 0; i < 1200 && detour.state == State::Driving; ++i)
        detour.step(sprint, 1.f / 120, 1, 0, 0);
    if (detour.state != State::Finished || abs(sprint.length() - detour.covered - 25) > 1)
        return 40;
    editor.map = {};
    Course empty(editor.map, true);
    if (empty.ground(Layout::center({15, 15})) != turf || world(empty).empty())
        return 37;
    for (float angle : {0.f, .82f, 3.14f}) {
        editor.orbit = angle;
        editor.tilt = angle == 0 ? 0.f : .75f;
        auto camera = editor.view(1280, 720);
        for (ivec2 cell : {ivec2(7, 6), ivec2(8, 8), ivec2(9, 7)}) {
            auto mouse = camera.screen(Layout::center(cell) + vec3(60, 0, -60));
            if (camera.pick(mouse, empty) != cell)
                return 38;
        }
    }
    editor.paint({4, 9}, false);
    editor.paint({4, 6}, false);
    editor.paint({7, 6}, false);
    if (editor.map.trace().connected != 7 || !editor.map.get({4, 6}).corner())
        return 8;
    editor.restore(editor.undo, editor.redo);
    if (editor.map.start() != -1)
        return 9;
    editor.restore(editor.redo, editor.undo);
    Course bend(editor.map);
    Race driver;
    driver.v = 40;
    driver.yaw = .45f;
    for (int i = 0; i < 80; i++)
        driver.step(bend, 1.f / 120, 1, 0, 0);
    if (!driver.grass || driver.state != State::Driving || driver.x < 6)
        return 10;
    for (int i = 0; i < 160; i++)
        driver.step(bend, 1.f / 120, 1, 0, -1);
    for (int i = 0; i < 360 && driver.grass; i++)
        driver.step(bend, 1.f / 120, 1, 0, 0);
    if (driver.grass || driver.state != State::Driving || driver.yaw >= 0)
        return 11;
    Race noSteer;
    for (int i = 0; i < 1500 && !noSteer.grass; i++)
        noSteer.step(bend, 1.f / 120, 1, 0, 0);
    if (!noSteer.grass || noSteer.state != State::Driving || noSteer.s < tileSize * 3)
        return 17;
    Layout cross;
    cross.put({4, 5}, {'A', 0});
    cross.put({4, 4}, {'V', 0});
    cross.put({4, 3}, {'T', 0});
    Course overpass(cross);
    if (overpass.spans.size() != 2 || overpass.sample(204).p.y < 9)
        return 12;
    int span = 0;
    float s = 0, x = 0;
    if (!overpass.project(Layout::center({4, 4}), s, x, span) || span != 1)
        return 18;
    auto approach = [](const Course &course, float side, float speed) {
        Frame mid = course.sample((tileSize + course.length()) * .5f);
        Race r;
        r.grass = true;
        r.v = speed;
        r.body.p = mid.at(12 * side, 0);
        r.body.p.y = turf;
        r.body.f = normalize(glm::cross(Y, mid.f)) * side;
        r.body.r = glm::cross(r.body.f, Y);
        for (int i = 0; i < 120 && r.grass && r.v > 0 && r.state == State::Driving; ++i)
            r.step(course, 1.f / 120, 1, 0, 0);
        return r;
    };
    straightMap.put({8, 7}, {'B', 0});
    Course bank(straightMap);
    auto stopped = approach(bank, -1, 12);
    if (!stopped.grass || stopped.v != 0 || stopped.state != State::Driving ||
        approach(bank, -1, 40).state != State::Crashed || approach(bank, 1, 12).grass)
        return 41;
    straightMap.put({8, 7}, {'U', 0});
    Course bridge(straightMap);
    auto underneath = approach(bridge, 1, 40);
    if (underneath.state != State::Driving || underneath.body.p.x > -6)
        return 42;
    Layout ridge = straightMap;
    ridge.put({8, 7}, {'H', 0});
    ridge.put({8, 6}, {'S', 0});
    Course raisedCrest(ridge);
    for (float offset : {-4.f, 0.f, 4.f}) {
        Race pass;
        pass.x = offset;
        for (int i = 0; i < 3000 && pass.state == State::Driving; ++i)
            pass.step(raisedCrest, 1.f / 120, pass.v < 32, pass.v > 33, 0);
        if (pass.state != State::Finished)
            return 75;
    }
    for (char kind : {'Y', 'G'}) {
        Layout site;
        site.put({8, 8}, {kind, 1});
        Course building(site);
        Race car;
        car.jumping = true;
        float height = kind == 'Y' ? 8.375f : 12.3f;
        car.body.p.y = height + .05f;
        car.velocity = {20, -7, 0};
        car.body = car.body.turned(piF / 2);
        car.v = length(car.velocity);
        for (int i = 0; i < 30; ++i)
            car.step(building, 1.f / 120, 1, 0, 0);
        if (car.jumping || car.state != State::Driving || abs(car.body.p.y - height) > .01f ||
            car.body.p.x < 4)
            return 76;
        for (int i = 0; i < 60 && !car.jumping; ++i)
            car.step(building, 1.f / 120, 1, 0, 0);
        if (!car.jumping || car.body.p.y < height - .1f || car.velocity.x < 15)
            return 77;
    }
    Race impact;
    impact.s = 300;
    impact.v = 38;
    impact.yaw = .5f;
    for (int i = 0; i < 80; i++)
        impact.step(overpass, 1.f / 120, 1, 0, 0);
    if (impact.state != State::Crashed)
        return 13;
    for (char k : roads) {
        if (k == 'A')
            continue;
        Layout l;
        l.put({8, 8}, {'A', 0});
        l.put({8, 7}, {k, 0});
        Course piece(l);
        if (l.trace().connected != 2 || piece.length() < 200)
            return 14;
        for (const auto &f : piece.path)
            if (!(length(f.up()) > .999f))
                return 15;
    }
    Layout terrain;
    terrain.put({8, 8}, {'A', 0});
    terrain.put({8, 7}, {'E', 0, 3});
    terrain.put({8, 7}, {'T', 0});
    if (terrain.get({8, 7}).height() != 36)
        return 19;
    terrain.put({8, 7}, {'E', 0, 4});
    if (!loaded.decode(terrain.encode()) || loaded != terrain || loaded.get({8, 7}).kind != 'T')
        return 20;
    Course bore(loaded);
    if (bore.ground(Layout::center({8, 7})) < 46 || bore.sample(204).p.y != 0)
        return 21;
    Layout mountain = straightMap;
    mountain.put({8, 7}, {'T', 0, 2});
    mountain.put({8, 6}, {'S', 0});
    Course crossing(mountain);
    for (float direction : {-1.f, 1.f}) {
        Race car;
        car.grass = true;
        car.v = 18;
        auto axis = crossing.tunnels.front().axis;
        car.body = axis.turned(direction < 0 ? piF : 0);
        car.body.p.y = crossing.ground(car.body.p);
        bool clearedPortal = false;
        for (int i = 0; i < 900 && car.grass && car.state == State::Driving; ++i) {
            vec3 before = car.body.p;
            car.step(crossing, 1.f / 120, 1, 0, 0);
            if (distance(before, car.pose(crossing).p) > 1)
                return 78;
            if (car.jumping && dot(car.body.p - axis.p, axis.f) * direction > Tunnel::length)
                clearedPortal = true;
        }
        if (!clearedPortal || car.grass || car.state != State::Driving)
            return 78;
    }
    std::string previous = "RG1:";
    for (auto t : terrain.tiles) {
        previous += t.kind;
        previous += char('0' + t.dir);
    }
    if (!loaded.decode(previous) || loaded.get({8, 7}).height() != 24)
        return 22;
    std::string rg2 = terrain.encode().substr(0, 4 + terrain.tiles.size() * 3);
    rg2[2] = '2';
    if (!loaded.decode(rg2) || loaded != terrain)
        return 44;
    Layout legacy;
    legacy.put({8, 9}, {'A', 0});
    legacy.put({8, 8}, {'J', 0});
    legacy.put({8, 7}, {'R', 0});
    legacy.put({8, 6}, {'r', 0});
    auto rg3 = legacy.encode();
    rg3[2] = '3';
    if (!loaded.decode(rg3) || loaded.get({8, 8}).kind != 'g' || loaded.get({8, 7}).kind != 'e' ||
        loaded.get({8, 6}).kind != 'b')
        return 58;
    for (std::string_view pieces : {"AJjSS", "AJRLSS", "ALRLSS", "ADSS"}) {
        Layout line;
        for (int i = 0; i < int(pieces.size()); ++i)
            line.put({8, 9 - i}, {pieces[i], pieces[i] == 'L' && i > 1 ? 2 : 0});
        if (pieces[1] == 'D') {
            auto top = Terrain::node(Layout::center({8, 8}));
            for (int j = -21; j <= 4; ++j)
                line.terrain.set(top + ivec2(0, j), 12 - 3 * std::max(j, 0));
        }
        if (!loaded.decode(line.encode()) || loaded != line)
            return 59;
        Course runway(line);
        for (float limit : {6.f, 66.f}) {
            Race car;
            int flights = 0;
            char landing = 0;
            for (int i = 0; i < 20000 && car.state == State::Driving; ++i) {
                bool flying = car.jumping;
                vec3 before = car.pose(runway).p;
                car.step(runway, 1.f / 120, car.v < limit, car.v > limit + 1, 0);
                if (!flying && car.jumping) {
                    if (distance(before, car.body.p) < .95f * car.v / 120)
                        return 64;
                    if (pieces[1] == 'D' && (abs(car.body.p.z) > .4f || car.velocity.y < 7))
                        return 65;
                    ++flights;
                }
                if (flying && !car.jumping && !landing)
                    landing = runway.sample(car.s).kind;
            }
            if (limit == 6 && pieces[1] == 'J') {
                if (car.state != State::Crashed)
                    return 60;
                continue;
            }
            if (car.state != State::Finished || car.covered < runway.length() - .1f)
                return 61;
            // At speed the downhill ramp also drops away under the car.
            if (limit == 6 ? flights != 0 : flights != (pieces[2] == 'R' ? 2 : 1))
                return 62;
            if (limit == 66 && landing != pieces[2])
                return 63;
        }
        if (pieces[1] == 'J') {
            Race wide;
            wide.s = runway.path[runway.ends[0]].s + 80;
            wide.v = 40;
            wide.x = 5.99f;
            wide.yaw = .2f;
            wide.step(runway, 1.f / 120, 0, 0, 0);
            if (!wide.jumping || wide.state != State::Driving || wide.velocity.x < 7)
                return 66;
        }
    }
    Workshop hills;
    hills.map = {};
    hills.map.put({8, 9}, {'A', 0});
    hills.map.put({8, 8}, {'L', 0, 3});
    hills.map.put({8, 7}, {'r', 0, 3});
    hills.map.put({9, 7}, {'L', 3, 3});
    hills.map.put({10, 7}, {'S', 1});
    auto node = Terrain::node(Layout::center({7, 8}));
    hills.height = 21;
    hills.sculpt(node, false);
    hills.sculpt(node + ivec2(0, 4), false);
    if (hills.map.terrain.get(node + ivec2(0, 2)) != 21 || hills.map.get({8, 8}).kind != 'L')
        return 45;
    hills.restore(hills.undo, hills.redo);
    if (hills.map.terrain.get(node) != 0)
        return 46;
    hills.restore(hills.redo, hills.undo);
    hills.map.terrain.set(node + ivec2(-4, 0), -7);
    hills.map.terrain.set(Terrain::node(Layout::center({8, 8})), 48);
    hills.map.terrain.set(Terrain::node(Layout::center({8, 9})), 3);
    auto underTurn = Terrain::node(Layout::center({8, 7}) + vec3(17, 0, 17));
    hills.map.terrain.set(underTurn, -8);
    if (!loaded.decode(hills.map.encode()) || loaded != hills.map)
        return 47;
    Course elevated(loaded);
    if (abs(elevated.ground(Terrain::point(node)) - turf - 21) > .01f ||
        abs(elevated.ground(Terrain::point(node + ivec2(-4, 0))) - turf + 7) > .01f ||
        elevated.ground(Layout::center({8, 8})) > 8 ||
        abs(elevated.ground(Layout::center({8, 9})) - turf - 3) > .01f ||
        abs(elevated.ground(Terrain::point(underTurn)) - turf + 8) > .01f)
        return 48;
    if (elevated.path[elevated.ends[1]].p.y != 18 || elevated.path[elevated.ends[2]].p.y != 18 ||
        elevated.path[elevated.ends[3]].p.y != 0)
        return 49;
    for (float speed : {12.f, 36.f}) {
        Race rail;
        rail.s = tileSize * 1.5f;
        rail.v = speed;
        rail.x = 4.7f;
        rail.yaw = .5f;
        for (int i = 0; i < 30; i++)
            rail.step(elevated, 1.f / 120, 0, 0, 0);
        if (speed < 20 ? rail.state != State::Driving || rail.grass || rail.x > 4.77f
                       : rail.state != State::Crashed)
            return 50;
    }
    Race high, noTurn;
    for (int i = 0; i < 2400 && noTurn.state == State::Driving; ++i)
        noTurn.step(elevated, 1.f / 120, 1, 0, 0);
    // At full throttle the car clears the outside rail and lands beyond the bend.
    if (noTurn.state != State::Driving || !noTurn.grass || abs(noTurn.body.p.x) > .1f)
        return 52;
    for (int i = 0; i < 4000 && high.state == State::Driving; ++i) {
        float desired = elevated.sample(high.s + high.v * .1f).heading - .05f * high.x;
        high.step(elevated, 1.f / 120, high.v < 30, 0, clamp((desired - high.yaw) * 9, -1.f, 1.f));
    }
    if (high.state != State::Finished)
        return 51;
    Layout rolling;
    rolling.put({8, 9}, {'A', 0});
    rolling.put({8, 8}, {'D', 0});
    rolling.put({8, 7}, {'d', 0});
    rolling.put({9, 7}, {'I', 1});
    auto crest = Terrain::node(Layout::center({8, 8}));
    for (int i = -1; i <= 1; ++i)
        for (int j = -4; j <= 4; ++j)
            rolling.terrain.set(crest + ivec2(i, j), 20 - i * 3 - abs(j) * 4);
    Course hillside(rolling);
    auto peak = hillside.path[hillside.ends[0] + (hillside.ends[1] - hillside.ends[0]) / 2];
    if (abs(peak.p.y - 20) > .01f || hillside.sample(peak.s - 10).f.y < .15f ||
        hillside.sample(peak.s + 10).f.y > -.15f || !hillside.supports.empty())
        return 53;
    Race verge;
    verge.s = peak.s;
    verge.x = 5.99f;
    verge.v = 12;
    verge.yaw = piF / 2;
    verge.step(hillside, 1.f / 120, 1, 0, 0);
    if (!verge.grass || verge.state != State::Driving || verge.body.p.y < 18)
        return 54;
    verge.body = verge.body.turned(piF);
    for (int i = 0; i < 10 && verge.grass; ++i)
        verge.step(hillside, 1.f / 120, 1, 0, 0);
    if (verge.grass || verge.state != State::Driving || abs(verge.s - peak.s) > .1f)
        return 55;
    {
        auto mesh = world(hillside);
        for (size_t i = 0; i < mesh.size(); i += 3) {
            auto &a = mesh[i], &b = mesh[i + 1], &c = mesh[i + 2];
            if (a.mat != 9 || a.color.z + b.color.z + c.color.z > 0)
                continue;
            vec3 p = (a.p + b.p + c.p) / 3.f;
            if (abs(p.y - hillside.ground(p) + turf) > .01f)
                return 56;
        }
    }
    rolling.put({8, 8}, {'O', 0});
    if (Course(rolling).ground(Layout::center({8, 8})) > 0)
        return 57;
    terrain.put({8, 7}, {'Q', 0});
    terrain.put({9, 8}, {'W', 1});
    terrain.put({9, 7}, {'W', 3});
    Course roll(terrain);
    for (float offset : {-2.f, 0.f, 2.f}) {
        Race pass;
        pass.s = pass.covered = pass.furthest = tileSize;
        pass.v = 25;
        pass.x = offset;
        Race missed = pass;
        for (int i = 0; i < 1200 && missed.state == State::Driving; i++)
            missed.step(roll, 1.f / 120, 1, 0, 0);
        if (missed.state != State::Falling || missed.yaw != 0)
            return 36;
        for (int i = 0; i < 1200 && pass.state == State::Driving; i++) {
            float desired = roll.sample(pass.s + pass.v * .1f).heading - .05f * pass.x;
            pass.step(roll, 1.f / 120, 1, 0, clamp((desired - pass.yaw) * 9.f, -1.f, 1.f));
        }
        if (pass.state != State::Finished || pass.grass)
            return 23;
    }
    Race coast;
    coast.s = tileSize;
    coast.v = 25;
    for (int i = 0; i < 1200 && coast.state == State::Driving; i++)
        coast.step(roll, 1.f / 120, 0, 0, 0);
    if (coast.state != State::Falling)
        return 24;
    Builder lake;
    water(lake, roll.water);
    int joined = 0;
    for (auto &v : lake.mesh)
        if (v.p.z == -tileSize / 2 && abs(v.p.x - tileSize) < 60) {
            if (v.mat != 7 || v.color.x < 8 || roll.ground(v.p) >= v.p.y)
                return 25;
            ++joined;
        }
    if (!joined)
        return 26;
    Layout testMap;
    testMap.put({8, 9}, {'A', 0});
    testMap.put({8, 8}, {'D', 0});
    testMap.put({8, 7}, {'I', 0});
    testMap.put({9, 8}, {'W', 0});
    testMap.put({9, 7}, {'W', 0});
    testMap.put({7, 7}, {'Y', 3});
    testMap.put({8, 6}, {'Z', 0});
    Course testTrack(testMap);
    for (float z : {-100.f, -68.f, 0.f}) {
        if (testTrack.water.depth({7, 0, z}) > 0 || testTrack.water.depth({10, 0, z}) <= 0)
            return 27;
    }
    for (auto &[prop, kind] : testTrack.props)
        if (kind == 'Y' && (abs(prop.p.x) > 32 || abs(prop.p.x) < 16))
            return 28;
    Race asphalt, ice;
    asphalt.v = ice.v = 40;
    ice.s = tileSize * 2 + 4;
    for (int i = 0; i < 90; i++) {
        asphalt.step(testTrack, 1.f / 120, 1, 0, i < 35);
        ice.step(testTrack, 1.f / 120, 1, 0, i < 35);
        if (i == 34 && !(asphalt.slip > .02f && ice.slip > asphalt.slip * 2))
            return 29;
    }
    if (ice.slip < .15f || abs(asphalt.slip) > .01f)
        return 30;
    for (int i = 0; i < 420 && ice.state == State::Driving; i++)
        ice.step(testTrack, 1.f / 120, 1, 0, 0);
    if (ice.state != State::Splash || ice.body.p.y < -.1f)
        return 31;
    for (int i = 0; i < 420; i++)
        ice.step(testTrack, 1.f / 120, 1, 0, 1);
    if (ice.body.p.y > -2 || ice.state != State::Splash)
        return 32;
    TireTrails tracks;
    Race dirt;
    dirt.s = tileSize + 10;
    dirt.v = 20;
    dirt.x = 2;
    for (int i = 0; i < 120; i++) {
        dirt.step(testTrack, 1.f / 120, 0, 0, 0);
        tracks.record(testTrack, dirt);
    }
    if (tracks.tracks.size() < 40 || tracks.tracks.front().a.center.x < .9f)
        return 33;
    for (float x = -6; x <= 6; x += .25f)
        for (float speed : {12.f, 32.f}) {
            Race bypass;
            bypass.s = tileSize * 3;
            bypass.x = x;
            bypass.v = speed;
            for (int i = 0; i < 900 && bypass.state == State::Driving && bypass.v > 0; i++)
                bypass.step(testTrack, 1.f / 120, bypass.v < speed, 0, 0);
            if (speed < 20 ? bypass.state != State::Driving || bypass.v != 0 : bypass.state != State::Crashed)
                return 34;
        }
    Race weave;
    weave.s = weave.covered = weave.furthest = tileSize * 3;
    weave.v = 18;
    for (int i = 0; i < 1500 && weave.state == State::Driving; i++) {
        float phase = (weave.s - tileSize * 3) * piF / 27;
        float target = std::atan(-.39f * sin(phase)) - .11f * (weave.x - 3.4f * cos(phase));
        weave.step(testTrack, 1.f / 120, weave.v < 18, 0, clamp((target - weave.yaw) * 12, -1.f, 1.f));
    }
    if (weave.state != State::Finished)
        return 35;
    for (float risk : {0.f, 1.f}) {
        Driver driver = drivers[1];
        driver.mistakeChance = risk;
        rival.reset(&driver, 1);
        rival.car.s = rival.car.covered = rival.car.furthest = tileSize * 3;
        rival.car.v = 18;
        rival.car.x = 0;
        for (int i = 0; i < 1500 && rival.car.state == State::Driving; ++i)
            rival.step(testTrack, 1.f / 120);
        if (risk ? rival.car.state != State::Crashed || !rival.retired : rival.car.state != State::Finished)
            return 81;
    }
    return 0;
}

void style() {
    auto &s = ui::GetStyle();
    s.WindowRounding = 8;
    s.FrameRounding = 4;
    s.WindowPadding = {18, 15};
    s.FramePadding = {10, 7};
    s.WindowBorderSize = 1;
    s.FontSizeBase = 16;
    s.Colors[ImGuiCol_WindowBg] = {.022, .047, .073, .91};
    s.Colors[ImGuiCol_Border] = {.57, .76, .84, .24};
    s.Colors[ImGuiCol_FrameBg] = {.12, .19, .24, 1};
    s.Colors[ImGuiCol_FrameBgHovered] = {.14, .34, .36, 1};
    s.Colors[ImGuiCol_CheckMark] = {.28, 1, .81, 1};
    s.Colors[ImGuiCol_SliderGrab] = {.21, .9, .74, 1};
    s.Colors[ImGuiCol_Button] = {.115, .18, .23, 1};
    s.Colors[ImGuiCol_ButtonHovered] = {.21, .36, .43, 1};
    s.Colors[ImGuiCol_ButtonActive] = {.04, .48, .42, 1};
    s.Colors[ImGuiCol_Header] = {.05, .41, .4, 1};
    s.Colors[ImGuiCol_PlotHistogram] = {.19, .96, .78, 1};
    const char *font = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
    if (std::filesystem::exists(font))
        ui::GetIO().Fonts->AddFontFromFileTTF(font, 16);
}
const ImVec4 mint(.28, 1, .81, 1);
void speedometer(const Race &race, float w, float h) {
    auto draw = ui::GetBackgroundDrawList();
    float scale = std::min(1.f, std::min(w / 1050, h / 640));
    ImVec2 center(w - 112 * scale, h - 105 * scale);
    auto dial = [&](float fraction, float radius) {
        float angle = piF * (.78f + 1.44f * fraction);
        return ImVec2(center.x + radius * scale * cos(angle), center.y + radius * scale * sin(angle));
    };
    draw->AddCircleFilled(center, 92 * scale, IM_COL32(6, 13, 21, 222), 96);
    draw->AddCircle(center, 92 * scale, IM_COL32(179, 214, 230, 90), 96, 1.5f);
    float speed = clamp(race.v * 3.6f / 240, 0.f, 1.f);
    for (int i = 0; i <= 60; ++i) {
        float t = i / 60.f;
        ImU32 color = t > .83f ? IM_COL32(255, 113, 55, 255) : IM_COL32(77, 255, 210, 255);
        if (t > speed)
            color = i % 5 ? IM_COL32(91, 118, 135, 150) : IM_COL32(189, 213, 227, 230);
        draw->AddLine(dial(t, i % 5 ? 74 : 65), dial(t, 83), color, scale * (i % 5 ? 2 : 3));
    }
    draw->AddTriangleFilled(dial(speed, 77), dial(speed - .018f, 57), dial(speed + .018f, 57),
                            IM_COL32(255, 128, 54, 255));
    auto label = [&](const char *text, float offset, float size, ImU32 color) {
        ui::PushFont(nullptr, size * scale);
        auto extent = ui::CalcTextSize(text);
        draw->AddText({center.x - extent.x / 2, center.y + offset * scale - extent.y / 2}, color, text);
        ui::PopFont();
    };
    char digits[12];
    std::snprintf(digits, sizeof(digits), "%d", int(race.v * 3.6f));
    label(digits, -5, 48, IM_COL32_WHITE);
    label("KM/H", 26, 14, IM_COL32(181, 206, 222, 255));
    label(race.gear < 0 ? "R" : "D", 58, 23, IM_COL32(77, 255, 210, 255));
}
void panel(const char *id, float x, float y, float px = 0, float py = 0) {
    ui::SetNextWindowPos({x, y}, ImGuiCond_Always, {px, py});
    ui::Begin(id, nullptr,
              ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                  ImGuiWindowFlags_NoSavedSettings);
}
void hud(const Course &c, const Race &r, const Opponent &opponent, float best, bool pause) {
    auto [w, h] = ui::GetIO().DisplaySize;
    panel("time", 22, 22);
    auto pos = ui::GetCursorScreenPos();
    for (int i = 0; i < 3; ++i) {
        float x = pos.x + 2 + 7 * i;
        ui::GetWindowDrawList()->AddLine({x, pos.y + 15}, {x + 6, pos.y + 2},
                                         IM_COL32(73, 255, 207, 125 + i * 65), 4);
    }
    ui::Indent(31);
    ui::TextColored(mint, "RIDGELINE    /    %s", c.closed ? "CIRCUIT" : "SPRINT");
    ui::Unindent(31);
    ui::PushFont(nullptr, 34);
    ui::Text("%02d:%05.2f", int(r.time) / 60, std::fmod(r.time, 60.f));
    ui::PopFont();
    if (r.time < r.missedFinishUntil)
        ui::TextColored({1, .64f, .22f, 1}, "FINISH NOT COUNTED   /   Route skipped");
    else if (r.missedRoute(c))
        ui::TextColored({1, .64f, .22f, 1}, "MISSED ROUTE   /   Return to %.0f m", r.furthest);
    else if (r.grass || r.span)
        ui::TextColored(mint, "%s", r.grass ? "OFF ROAD" : "FREE DRIVE");
    else {
        ui::ProgressBar(r.s / c.length(), {231, 5}, "");
        ui::Text("%.0f / %.0f m", r.s, c.length());
    }
    if (best > 0)
        ui::TextColored(mint, "Best   %.2f s", best);
    ui::End();
    bool choosing = !r.time || pause || r.state == State::Finished;
    if (choosing || opponent.driver) {
        panel("opponent", w - 22, 22, 1, 0);
        if (auto driver = opponent.driver) {
            const Race &other = opponent.car;
            vec3 color = mix(driver->paint, vec3(1), .4f);
            ui::TextColored({color.r, color.g, color.b, 1}, "RIVAL   /   %s", driver->name);
            if (other.state == State::Finished)
                ui::Text("Finished   %.2f s", other.time);
            else if (opponent.retired)
                ui::TextUnformatted("Out of the race");
            else if (choosing)
                ui::Text("%s   /   %.0f km/h", driver->style, driver->maxSpeed * 3.6f);
            else {
                float gap = other.s - r.s;
                if (abs(gap) < 1)
                    ui::TextUnformatted("Side by side");
                else
                    ui::Text("You are %.0f m %s", abs(gap), gap > 0 ? "behind" : "ahead");
                ui::ProgressBar(other.s / c.length(), {180, 5}, "");
            }
        } else
            ui::TextColored(mint, "SOLO   /   Time trial");
        if (choosing)
            ui::TextUnformatted(r.time ? "O  Change rival and restart" : "O  Cycle opponents");
        ui::End();
    }
    speedometer(r, w, h);
    panel("keys", 22, h - 22, 0, 1);
    ui::TextColored(mint, "TAB  Workshop     C  Camera     R  Retry     P  Pause");
    if (opponent.collided)
        ui::TextColored({1, .38f, .18f, 1}, "COLLISION   /   Both drivers lose   /   R  Restart");
    else if (r.state == State::Splash && r.elapsed > 2.6f)
        ui::TextColored(mint, "SUBMERGED    /    R  Restart");
    else if (r.state == State::Crashed && r.elapsed >= 1.35f)
        ui::TextColored({1, .38f, .18f, 1}, "GAME OVER    /    R  Restart");
    else if (r.state == State::Driving && !r.grass &&
             (c.sample(r.s).kind == 'Q' || c.sample(std::min(r.s + 65, c.spans[r.span].y)).kind == 'Q'))
        ui::TextColored(mint, "ROLL   /   90+ km/h   /   Steer right in, left out");
    else if (!r.s)
        ui::TextUnformatted("W  Brake / Forward     A / D  Steer     S  Brake / Reverse");
    ui::End();
    if (r.state == State::Finished || pause) {
        panel("result", w * .5f, h * .36f, .5f, .5f);
        ui::PushFont(nullptr, 30);
        ui::TextColored(mint, "%s", r.state == State::Finished ? "Finish" : "Paused");
        ui::PopFont();
        if (r.state == State::Finished) {
            if (opponent.driver) {
                const Race &other = opponent.car;
                bool won = other.state != State::Finished || r.time < other.time;
                ui::TextColored(mint, "%s   /   vs %s", won ? "You win" : r.time == other.time ? "Tie" : "You lose",
                                opponent.driver->name);
            }
            ui::Text("%.2f seconds     R  Race again", r.time);
        } else
            ui::TextUnformatted("P  Resume");
        ui::End();
    }
}
int main(int argc, char **argv) try {
    if (argc > 1 && std::string(argv[1]) == "--test")
        return test();
    Renderer renderer(false);
    auto window = renderer.window;
    style();
    Workshop editor;
    Layout active = editor.map;
    Course c(active);
    renderer.upload(world(c));
    Race race;
    Opponent opponent;
    size_t selection = 0;
    std::mt19937 seeds(std::random_device{}());
    Dust dust;
    TireTrails trails;
    Meadow meadow;
    float best = 0, chasePitch = 0;
    bool edit = false, workshopScene = false, pause = false, hood = false;
    auto restart = [&] {
        race = {};
        opponent.reset(selection ? &drivers[selection - 1] : nullptr, seeds());
        chasePitch = 0;
        dust = {};
        trails = {};
        pause = false;
    };
    double prev = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        double now = glfwGetTime();
        float dt = std::min(.1f, float(now - prev));
        prev = now;
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        if (!w || !h) {
            glfwWaitEvents();
            continue;
        }
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ui::NewFrame();
        auto key = [](ImGuiKey k) { return ui::IsKeyPressed(k, false); };
        auto down = [](ImGuiKey a, ImGuiKey b) { return ui::IsKeyDown(a) || ui::IsKeyDown(b); };
        if (key(ImGuiKey_Escape))
            glfwSetWindowShouldClose(window, true);
        if (key(ImGuiKey_Tab)) {
            if (!edit || editor.map.start() >= 0)
                edit = !edit;
            else
                editor.message = "Place a start before driving";
            editor.previous = ivec2(-1);
            restart();
        }
        if (edit)
            editor.menu(edit, c);
        if (editor.map != active || workshopScene != edit) {
            if (editor.map != active)
                best = 0;
            active = editor.map;
            workshopScene = edit;
            c = Course(active, edit);
            meadow = {};
            renderer.upload(world(c));
        }
        Builder dynamic;
        Mesh particles;
        vec3 eye, target;
        mat4 vp;
        if (edit) {
            auto size = ui::GetIO().DisplaySize;
            auto camera = editor.view(size.x, size.y);
            eye = camera.eye;
            target = editor.focus;
            vp = camera.vp;
        } else {
            vec3 up;
            if (key(ImGuiKey_O) && (!race.time || pause || race.state == State::Finished)) {
                selection = (selection + 1) % (std::size(drivers) + 1);
                restart();
            } else if (key(ImGuiKey_R))
                restart();
            if (key(ImGuiKey_P))
                pause = !pause;
            if (key(ImGuiKey_C))
                hood = !hood;
            bool forward = down(ImGuiKey_W, ImGuiKey_UpArrow);
            bool reverse = down(ImGuiKey_S, ImGuiKey_DownArrow);
            float steer =
                int(down(ImGuiKey_D, ImGuiKey_RightArrow)) - int(down(ImGuiKey_A, ImGuiKey_LeftArrow));
            if (!pause) {
                int steps = int(ceil(dt * 120));
                for (int i = 0; i < steps; ++i) {
                    float step = dt / steps;
                    opponent.raceStep(c, race, step, int(forward) - int(reverse), forward && reverse, steer);
                    trails.record(c, race);
                }
                if (race.state == State::Finished && (!best || race.time < best))
                    best = race.time;
            }
            Frame a = race.pose(c);
            if (race.state == State::Splash) {
                up = Y;
                target = a.p;
                target.y = .5f;
                eye = target + race.cameraOffset;
            } else if (race.state == State::Falling || race.state == State::Crashed) {
                up = Y;
                target = a.at(0, .65f);
                eye = target + race.cameraOffset;
                if (race.state == State::Crashed && !race.side)
                    eye = target + race.cameraOffset * (1 - .47f * smoothstep(0.f, 1.6f, race.elapsed));
            } else {
                up = a.up();
                Frame chase = a.turned(-.78f * race.slip);
                if (a.kind == 'O' || a.kind == 'Q' || a.kind == 'B' || hood)
                    chasePitch = chase.f.y;
                else {
                    chasePitch = mix(chasePitch, chase.f.y, 1 - exp(-6.f * dt));
                    vec3 flat = normalize(vec3(chase.f.x, 0, chase.f.z));
                    chase.f = flat * sqrt(std::max(0.f, 1 - chasePitch * chasePitch)) + Y * chasePitch;
                    chase.r = normalize(chase.r - chase.f * dot(chase.f, chase.r));
                    up = chase.up();
                }
                eye = hood ? a.at(0, 1.37, .55) : chase.at(0, 3.08, -7.36);
                target = hood ? a.at(0, 1.21f, 9) : chase.at(0, 1.04f, 9);
            }
            vehicle(dynamic, a, race.travel, race.braking && race.state == State::Driving);
            if (!pause) {
                bool dirt = race.state == State::Driving && !race.grass && !race.jumping && a.kind == 'D' &&
                            race.v > 3;
                dust.update(std::min(.1f, ui::GetIO().DeltaTime), a, dirt ? race.v : 0);
            }
            particles = dust.draw(eye, target, up);
            if (!race.jumping && (race.state == State::Driving || race.state == State::Finished))
                contactShadow(particles, a);
            if (race.state == State::Crashed)
                crashEffects(dynamic, race);
            if (race.state == State::Splash)
                spray(particles, race, eye, target);
            if (opponent.driver) {
                const Race &other = opponent.car;
                Frame rival = other.pose(c);
                if (opponent.collided || distance(eye, rival.p) > 3) {
                    if (!other.jumping && (other.state == State::Driving || other.state == State::Finished))
                        contactShadow(particles, rival);
                    Builder model;
                    vehicle(model, rival, other.travel, other.braking, opponent.driver->paint);
                    if (other.state == State::Crashed)
                        crashEffects(model, other);
                    dynamic.mesh.insert(dynamic.mesh.end(), model.mesh.begin(), model.mesh.end());
                }
            }
            trails.draw(dynamic, eye);
            meadow.draw(dynamic, c, eye);
            hud(c, race, opponent, best, pause);
            mat4 projection = perspective(radians(61.f), float(w) / h, .28f, 5400.f);
            projection[1][1] *= -1;
            vp = projection * lookAt(eye, target, up);
        }
        ui::Render();
        vec4 splash = race.state == State::Splash
                          ? vec4(race.impact.p.x, race.impact.p.z, race.elapsed, race.side)
                          : vec4(0);
        renderer.draw({vp, vec4(eye, edit ? -1 : 1), vec4(target, 0),
                       vec4(float(now), visibleReflection(c, vp) ? 1 : 0, 0, 0), splash},
                      dynamic.mesh, true, particles);
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
