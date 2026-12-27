# Ridgeline

A single-player C++20/Vulkan time trial set in a procedurally generated alpine valley.
The default 1.79 km circuit has two loops, a tunnel, a roll, a bridge and four banked turns.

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
| W / Up | Drive forward or brake while reversing |
| S / Down | Reverse (up to 36 km/h) or brake while moving forward |
| A, D / Left, Right | Steer |
| C | Toggle chase and hood view |
| O | Cycle opponents before starting, while paused, or at the finish |
| R / P | Restart / pause |
| Tab | Switch between workshop and driving (resets the run) |
| Esc | Quit |

Press the opposite direction to brake. Keep holding it to change direction
after stopping. Hold both to brake without shifting. The speedometer shows
**R** in reverse.

**Racing a rival:** Solo is the default. Press **O** to cycle through Pip
(cautious rookie), Juno (fastest on straights, prone to mistakes), Vale
(strongest in corners), and back to solo. Both cars start on your first
throttle input. The rival steers, brakes and takes jumps under the same
physics as you. If the cars touch during the race, both drivers lose. If
your rival crashes alone, you still need to finish. **R** retries with the same rival.
Changing rivals while paused or at the finish resets the run.

Keep accelerating through loops. Steer slightly right on the climb and left
on the descent, then straighten out as the exit bends back to the grid.
Releasing the steering keys holds your heading, not the road's.

For the **Roll** (corkscrew), line up with the turquoise stripe before entry.
Aim for at least 90 km/h and keep accelerating. Steer right in short taps on
the way up, then steer left after the midpoint to straighten out. Follow the
stripe, not the horizon. Coasting can leave you too slow to stay inverted.

Tire grip limits how quickly the car can change direction. Hard turns and
braking can start a slide. Slow down before ice, and countersteer early:
the car can keep sliding sideways even after you straighten the wheels.
Dirt retains the recent tracks of your rear tires until restart.

To finish, drive at least 85% of the route in order. Short trips across the
grass are fine. If you skip too much, the HUD shows where to rejoin.
Driving the same stretch twice doesn't count as extra progress.

Ordinary roads have open shoulders. Drive over the curb to cross the grass
at reduced speed, then steer back onto the pavement. You can rejoin a bank
from its low side, but the raised outer wall is solid. Trees, buildings and
lakes can sit just beyond the verge. Water entry ends the run. On a slalom,
slow down and weave left, right, left, right through the alternating gaps.

## Workshop

Press **Tab** to edit directly on the 3D track. Each of the 16 x 16 tiles
spans 136 metres. Toggle **Grid** to hide the guides without losing snapping.

Scroll to zoom at the pointer, middle-drag to pan, and **Shift + middle-drag**
to orbit and tilt. Press **F** to fit the entire map in a north-up overhead view.

1. Choose **New**, then drag **Draw** through the grid. The first tile becomes
   the start, and corners follow the direction you drag. Finish a circuit by
   returning to the start from behind the orange arrow.
2. Pick a brush to replace tiles. **R** rotates the brush.
   Right-drag to erase. **Ctrl+Z** and **Ctrl+Y** undo and redo strokes.
3. Follow the highlighted route from the start. A gap or mismatched connection
   ends the sprint. Crossings go straight through; rotate a flyover to choose
   which road goes over the other.
4. Press **Tab** to drive. **Demo** restores the example.

Road brushes include asphalt, dirt and ice straights and turns, banks,
S-bends, crossings, bridges, flyovers, crests, loops, jumps, rolls, half-pipes,
tunnels and slaloms. Leave a run-up before jumps and loops. Add hills, water,
forest, stands, garages and wind turbines on empty tiles.

Switch from **Track** to **Terrain** to sculpt the ground independently of
the road tiles. Each tile spans 8 x 8 terrain cells (17 metres each). Set a
height from -16 to 64 metres and drag to paint. Radius 1 edits one point;
larger brushes taper at the edges. Right-drag to restore level ground.
Ordinary roads follow the terrain, including dirt and ice bends. Use a wide
brush for gradual climbs. Stunts, tunnels, elevated decks and lakes keep
their clearance without erasing saved heights. Undo and redo work across
both layers.

Use **Raised** for a level elevated straight or **High turn** for a corner.
Connect them to the ground with **Ramp**. Its arrow points uphill, so rotate
the exit ramp 180 degrees. Match the elevation of adjoining pieces (6, 12,
18 or 24 metres). Open ends stay at deck height. You can sculpt
the ground beneath the deck. Raised pieces, bridges and the upper deck of
flyovers have guardrails. At low speed you can scrape along a rail;
hitting one at high speed ends the run.

Place **Takeoff** and **Landing** in adjacent cells with both arrows pointing
along the route. The pieces leave a gap between their lips. For a jump onto
an elevated straight, put **Raised** directly after **Takeoff** at the same
height instead. Speed and slope determine how far the car flies. Ease off
before a hilltop or ramp crest to keep the tires on the road.

Choose **Hill** or **Tunnel** and set **Elevation** before painting. The four
levels range from 12 to 48 metres. A tunnel painted onto a hill keeps the
hill's height. Paint a hill over a tunnel to change its cover without removing
the road. Paint adjacent water tiles to form a single lake.

**Save** replaces `ridgeline.track` in the working directory. **Load** reads
all three versions of Ridgeline's grid format and can import older letter sequences that fit the
grid without overlapping. Imported sections are resized to grid dimensions.
