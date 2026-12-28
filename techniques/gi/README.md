# Cornell box lighting experiments

Build `03_gi` from the repository root with a configured motor_suites build tree.

```sh
cmake --build <build-dir> --config Debug --target 03_gi
```

The example uses a procedural room, two fixed boxes and a movable square ceiling
light. It runs on gen4 and needs no external assets.

## Comparing the methods

1. Start in **Direct** to see illumination and soft shadows from the ceiling light.
2. Select **Radiosity** or **Voxel cones**. Keep the lamp, bounce count and GI gain
   unchanged while switching. A gain of 1 displays unscaled indirect light.
3. Disable **Draw side walls**. The walls disappear from the draw call but stay
   in both transport models. The red and green reflections on the white blocks
   should remain visible. Orbit the camera to inspect them.
4. Use **Indirect only** to isolate reflected light, **Flat patches** to inspect
   spatial resolution, and **Move light** to exercise the cached transport.

## What is computed

[The scene](cornell.hpp) divides each face into patches. The CPU samples the
light at each patch and tests visibility against the two oriented boxes.
The [MSL shader](03_gi.cpp) separately evaluates direct lighting per pixel,
so shadow detail is independent of the patch grid. It adds indirect light
interpolated within each face before HDR tone mapping and optional FXAA.

- [Radiosity](radiosity.hpp) caches visible patch pairs and reciprocal form
  factors. Each iteration exchanges the preceding bounce of diffuse radiance.
- [Voxel cone tracing](voxel_cones.hpp) voxelizes the patches into a 32³ grid.
  Nine cones per receiver gather light through four mip levels. The static
  opacity and cone footprints are reusable. Changing the cone angle rebuilds
  the footprints. Each bounce injects new radiance and rebuilds its mip values.

Both solvers run on the CPU. The camera has no effect on transport. Moving the
lamp updates the lighting, while moving geometry would require rebuilding the
caches. **Last solve** measures the latest indirect solve, including cone setup
when needed. It excludes direct lighting, mesh upload and rendering.

These are diffuse approximations. The patch grid smooths small features and the
coarse, isotropic voxel hierarchy can leak or lose light near thin surfaces.
The room has an open front, so some light escapes.
