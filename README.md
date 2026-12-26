# Ridgeline

A single-player C++20/Vulkan time trial set in a procedurally generated alpine valley.
The default 1.28 km circuit has two vertical loops, two crests and four banked turns.

## Build and play

On Ubuntu 26.04, with a working Vulkan graphics driver:

```sh
sudo apt install build-essential cmake pkg-config libvulkan-dev glslang-tools libglfw3-dev libglm-dev libimgui-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ridgeline
```

The build uses the packaged Dear ImGui 1.92.2b library with its Vulkan and GLFW backends.
Keep the compiled shaders in the build directory. `ctest --test-dir build` runs the
course and driving simulation checks without opening a window.

| Control | Action |
| --- | --- |
| W / Up | Accelerate and start the timer |
| S / Down | Brake |
| A, D / Left, Right | Steer |
| C | Toggle chase and hood view |
| R / P | Restart / pause |
| Tab | Switch between workshop and driving (resets the run) |
| Esc | Quit |

Keep accelerating through the loops. Steer into bends yourself: releasing the
steering keys holds your heading. A slow rail impact stops the car; steer away
and accelerate to recover. Hitting a rail at 72 km/h or faster ends the run.
If you lose grip in a loop, the car falls under gravity and crashes on impact.
Press R to restart.

## Workshop

Select a section in the list, then insert a piece after it or remove it. The selected
section is highlighted in green. Use **Focus selection**, **Orbit** and **Zoom** to
inspect it. **New** starts with one straight; **Demo** restores the built-in course.
**Save** replaces `ridgeline.track` in the working directory; **Load** opens it.

The file is a line of up to 48 letters: `S` straight, `L` or `R` banked quarter
turn, `O` loop with a 15 m rightward exit offset, `H` crest. A layout that ends
at its starting point and heading becomes a circuit; otherwise it's a sprint.
Leave a run-up before loops. The editor permits overlaps and doesn't check
clearance or whether a layout is driveable.
