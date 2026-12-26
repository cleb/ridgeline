# Driving physics

No tile may steer or center the car for the player. The surface supplies pitch
and bank, but changes in the required steering direction must be represented
in `Frame::heading`, including on inverted or twisting sections. Never copy
the road heading into the driver's yaw to keep the car on course.

For turns and stunts that change direction, check both a throttle-only miss
and a successful steered run in `main.cpp` (`ridgeline --test`).
