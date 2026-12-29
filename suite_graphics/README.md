# suite_graphics

Each of the 25 examples opens one window with Motor's automatic graphics backend
selection. Close the window to exit. These are interactive examples for visual
inspection. CTest does not check the rendered images.

Each target has the same name as its C++ source file without the extension.
For example, build the two introductory examples from a configured build tree
with `cmake --build <build-dir> --config Debug --target 00_simple_rendering 01_simple_msl`.
Use `--config Release` for the optimized build.

The native examples supply GLSL, GLSL ES and HLSL programs. Their Motor Shading
Language (MSL) counterparts describe the same rendering operations in one source.

## Building all examples

With a configured Visual Studio build in `build`, run this PowerShell snippet
from the repository root. Each top-level `.cpp` file in this suite corresponds
to one target in [CMakeLists.txt](CMakeLists.txt). This builds both
configurations without opening any windows.

```powershell
$targets = Get-ChildItem -LiteralPath suite_graphics -File -Filter '*.cpp' |
    Sort-Object Name | Select-Object -ExpandProperty BaseName

foreach ($config in 'Debug', 'Release') {
    cmake --build build --config $config --target @targets
    if ($LASTEXITCODE) { throw "Graphics build failed in $config" }
}
```

## Comparing two render paths

Start with `00_simple_rendering` and `01_simple_msl`. Compare the pattern,
tint and placement at the same window size and on the same backend. If the
quad looks correct in both, try `02_framebuffer` to isolate the offscreen pass.
For live changes, `11_0_msl_auto` watches its own shader file. Save a visible
color change, check the result, then restore the file.

The basic textured quad uses six vertices for two triangles.
`09_01_stream_out` and `09_02_stream_out` need four distinct vertex IDs per
indexed quad because the shader selects a stream record with `vertex_id / 4`.
Keep that relationship intact when changing the geometry.

For a reproducible report, record the target, build configuration, backend,
window size, control values and what changed on screen. Compiling the C++
target alone cannot verify the rendered output.

## Drawing and framebuffers

| Target | What to look for |
| --- | --- |
| `00_simple_rendering` | Draw a textured quad directly to the window with native shaders. |
| `01_simple_msl` | Compare the checkerboard with the native version using the same mesh and texture. |
| `02_framebuffer` | Render the checkerboard into an offscreen color attachment. The second pass displays the whole attachment, including its clear color. |
| `03_01_multi_geometry` | Draw a square and an octagon with the same vertex layout. Each draw selects a different geometry linked to the shader. |
| `03_03_dyn_multi_geometry` | Toggle the square, octagon and cube. Re-enable a shape to check that its transform follows it when a link is reused. |
| `04_framebuffer_mrt` | Compare color, normals, depth and lighting for the same three rotating cubes in four views. |

## Buffers and texture arrays

| Target | What to look for |
| --- | --- |
| `05_array_object_raw` | Watch a grid of 96 cubes move. The native vertex shader uses the vertex ID to fetch placement, scale and color for each cube. |
| `06_array_object` | Compare MSL buffer reads with the native version. Both use the same animated grid. |
| `07_texture_array_raw` | The left panel shows all four layers. Select a layer for the right panel and compare it with its tile on the left. |
| `08_texture_array` | Repeat the layer selection with an MSL texture array sampler. |

## Streamout and geometry shaders

| Target | What to look for |
| --- | --- |
| `09_00_stream_out` | Compare the original quad with the transformed one. Each update uses the vertices captured by the previous pass. |
| `09_01_stream_out` | Read four streamout records as a data buffer in a native vertex shader. Each record drives one indexed quad. |
| `09_02_stream_out` | Compare the four quads against the native version using MSL to read the records. |
| `09_03_stream_out` | Watch particles fall and respawn. Each simulation step feeds the new positions and velocities back into the next step. |
| `10_00_gs_pass_through_raw` | A native geometry shader forwards the vertices and colors of two triangles. |
| `10_01_gs_pass_through` | Check that the MSL pass-through shader preserves the same geometry and colors. |
| `10_02_gs_generate` | The geometry shader expands four input points into four quads using triangle strips. |
| `10_03_gs_streamout` | Rotate the plane normal to filter points. The second pass uses the GPU's streamout count and draws larger quads along the boundary. |

## Shader sources, noise and display

| Target | What to look for |
| --- | --- |
| `11_0_msl_auto` | Edit and save [11_msl_auto.msl](working/shaders/11_msl_auto.msl) while the window is open. The example watches this file and reloads the shader. |
| `11_1_msl_libraries` | The [render shader](working/shaders/12_msl_libraries.render.msl) calls overloaded functions from the [math library](working/shaders/12_msl_libraries.math.msl) to transform the quad. |
| `11_2_msl_buildins_1` | Explore a slice of 3D Perlin noise on the GPU. Adjust the scale or animate the slice. |
| `11_3_msl_buildins_2` | Use the same controls to compare fractal Brownian motion with a single noise layer. |
| `12_noise_texture` | Change the seed or mix count to regenerate a gradient noise texture on the CPU. |
| `15_wire_shader_slots` | Change the tint, texture scale and offset of a rotating cube. The property editor and the animation supply shader inputs through wire slots. |
| `16_ghosting` | Follow the edges of a moving white square against black to check the display for visible trails. |

## Shared resources

[shader_quad.hpp](shader_quad.hpp) provides the textured quad and checkerboard.
The array examples share [array_scene.hpp](array_scene.hpp). The texture array
examples load the four PNG files in [working/images](working/images) through
[texture_array.hpp](texture_array.hpp). The four `11_*` examples and
`15_wire_shader_slots` read [working/shaders](working/shaders) through
[shader_source.hpp](shader_source.hpp). Only the examples that load files
receive `DATAPATH` from CMake.

[Earlier screenshots](readme_images) illustrate previous versions of the examples.
Colors, layouts and controls may differ from the current versions.
