#pragma once
#include <glm/glm.hpp>
#include <random>
#include <vector>

// Paint branches back to front into a premultiplied cutout for crossed tree cards.
inline std::vector<glm::u8vec4> pinePixels() {
    using namespace glm;
    std::vector<u8vec4> pixels(512 * 1024);
    std::mt19937 rng(94);
    auto random = [&]() { return std::generate_canonical<float, 20>(rng); };
    auto stroke = [&](vec2 a, vec2 b, float width, float light) {
        int steps = int(length(b - a)) + 1;
        auto value = uint8_t(clamp(light * 255, 1.f, 255.f));
        for (int i = 0; i <= steps; i++) {
            float t = float(i) / steps;
            ivec2 p = mix(a, b, t);
            int r = int(width * (1 - .8f * t));
            for (int y = p.y - r; y <= p.y + r; y++)
                for (int x = p.x - r; x <= p.x + r; x++)
                    if (x >= 0 && x < 512 && y >= 0 && y < 1024)
                        pixels[y * 512 + x] = {value, value, value, 255};
        }
    };
    stroke({256, 0}, {256, 1023}, 7, .14);
    for (int i = 0; i < 340; i++) {
        float y = 105 + 2.66f * i + random() * 12;
        float angle = i * 2.4f;
        float size = (12 + 235 * std::pow(1 - y / 1024, .74f)) * (.59f + .41f * random());
        vec2 root(256, y), dir(std::cos(angle), -.2f + .19f * std::sin(angle) + .14f * random());
        float brightness = (.23f + .39f * random() + .26f * y / 1024) * (.82f - .31f * dir.x);
        stroke(root, root + dir * size, 2, brightness * .4f);
        for (int j = 0; j < 45; j++) {
            float t = random();
            vec2 branch = root + dir * (size * t);
            vec2 twig = vec2(random() - .5f, random() - .63f) * (.35f * size * (1 - t) + 22);
            float shade = brightness * (.46f + .59f * t + .44f * random());
            stroke(branch, branch + twig, 2.8f, shade);
            for (int k = 0; k < 8; k++) {
                vec2 start = branch + twig * random();
                stroke(start, start + vec2(random() - .5f, random() - .37f) * 16.f, 1.6f,
                       shade * (.6f + .75f * random()));
            }
        }
    }
    return pixels;
}
