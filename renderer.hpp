#pragma once
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
struct Vertex {
    glm::vec3 p, n, color;
    float mat;
};
using Mesh = std::vector<Vertex>;
constexpr int meadowSize = 84;
constexpr int grassClumpsPerCell = 3;
struct Camera {
    glm::mat4 vp;
    glm::vec4 eye, center;
    glm::vec4 effects{};
    glm::vec4 splash{};
};
struct Renderer {
    GLFWwindow *window;
    Renderer(bool hidden);
    ~Renderer();
    void upload(const Mesh &);
    void draw(const Camera &, const Mesh &, bool showWorld = true, const Mesh &dust = {});
};
