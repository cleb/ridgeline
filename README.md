# Ridgeline

A single-player C++20/Vulkan time trial set in a procedurally generated alpine valley.
The default 1.77 km circuit has two loops, a tunnel, a roll, a bridge and four banked turns.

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

Keep accelerating through loops. Steer slightly right on the climb and left
on the descent, then straighten out as the exit bends back to the grid.
Releasing the steering keys holds your heading, not the road's.

Ordinary roads have open shoulders. Drive over the curb to cross the grass
at reduced speed, then steer back onto the pavement. You can also explore
disconnected roads. Leaving an elevated deck or losing grip in a loop can
send the car tumbling. Avoid water and high-speed impacts with obstacles.

## Workshop

Press **Tab** for the 16 x 16 map. Each tile spans 136 metres.

1. Choose **New**, then drag **Draw** through the grid. The first tile becomes
   the start, and corners follow the direction you drag. Finish a circuit by
   returning to the start from behind the orange arrow.
2. Pick a brush to replace tiles. **R** or the mouse wheel rotates the brush.
   Right-drag to erase. **Ctrl+Z** and **Ctrl+Y** undo and redo strokes.
3. Follow the highlighted route from the start. A gap or mismatched connection
   ends the sprint. Crossings go straight through; rotate a flyover to choose
   which road goes over the other.
4. Middle-click a tile, then choose **3D preview** to orbit and zoom around it.
   Press **Tab** to drive. **Demo** restores the example.

Road brushes include asphalt, dirt and ice straights and turns, banks,
S-bends, crossings, bridges, flyovers, crests, loops, jumps, rolls, half-pipes,
tunnels and slaloms. Leave a run-up before jumps and loops. Add hills, water,
forest, stands, garages and wind turbines on empty tiles.

**Save** replaces `ridgeline.track` in the working directory. **Load** reads
Ridgeline's grid format and can import older letter sequences that fit the
grid without overlapping. Imported sections are resized to grid dimensions.
