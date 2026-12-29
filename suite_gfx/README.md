# suite_gfx

The suite contains 14 interactive examples and one automated test. Each example
opens one window using Motor's automatic graphics backend selection. Close the
window to exit.

## Rendering

| Target | What to look for |
| --- | --- |
| `00_text_renderer` | Two fonts in one atlas, different point sizes and two text groups. |
| `01_00_primitive_renderer_2d` | Individual draw calls for 2D shapes and their layers. |
| `01_01_primitive_renderer_2d` | The same shapes submitted in batches using index-based callbacks. |
| `02_primitive_renderer_3d` | 3D primitives viewed through a perspective camera. |
| `03_sprite_renderer` | Three texture array slices drawn on two overlapping layers. |
| `04_sprite_sheet` | Four animations from two sheets with per-frame durations and pivots. |
| `05_spline_rendering_3d` | A quadratic Bezier spline, its control polygon and the moving control point. |
| `06_keyframes_3d` | One circle with separate keyframe tracks for position, color and radius. |

## Post-processing

| Target | What to look for |
| --- | --- |
| `07_ppp_hdr` | Animated glTF scene with depth and lighting passes. Switch cameras and adjust lighting and HDR settings. |
| `08_ppp_hdr_fxaa` | Compare an offscreen LDR image with and without FXAA. |
| `11_ppp_ssao` | Inspect the normals, raw ambient occlusion and blurred result. |
| `12_ppp_dof` | Adjust focus and bokeh on highlights at different distances. |
| `13_ppp_ssdo` | Compare the Cornell box with occlusion disabled, SSAO and SSDO. |

## Bounding volumes

`09_pr3d_collide` visualizes bounding volumes and point, ray and frustum tests.
Use the controls to change the view, projection and animation speed.

`10_bounding_volumes` runs without a window. It checks the bounds of axis-aligned
boxes, spheres and oriented boxes. For 32 rotations it compares the enclosing
box with the extrema of all eight corners. It also checks the Motor memory
balance on exit.

With `BUILD_TESTING=ON`, run the automated test from a configured build directory.

```sh
cmake --build . --config Debug --target 10_bounding_volumes
ctest -C Debug -R "^gfx_bounding_volumes$" --output-on-failure
```

## Assets

Only `00`, `03`, `04` and `07` read files from [working](working). The sprite
examples share the original images. [sprite_sheet.motor](working/sprite_sheet.motor)
defines the frame rectangles, pivots and durations for `04`.

## Screenshots from earlier versions

[Text](readme_images/00_text_renderer.jpg) |
[2D primitives](readme_images/01_primitive_renderer_2d.jpg) |
[3D primitives](readme_images/02_primitive_renderer_3d.jpg) |
[Sprites](readme_images/03_sprite_renderer.jpg) |
[Sprite sheets](readme_images/04_sprite_sheet.jpg) |
[Splines](readme_images/05_spline_rendering_3d.jpg) |
[Keyframes](readme_images/06_keyframes_3d.jpg)
