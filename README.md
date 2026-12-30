# motor_suites

[![CMake on Linux with OpenGL](https://github.com/aconstlink/motor_suites/actions/workflows/cmake-lin-gcc-gl.yml/badge.svg)](https://github.com/aconstlink/motor_suites/actions/workflows/cmake-lin-gcc-gl.yml)
[![CMake on Win32 with DirectX 11](https://github.com/aconstlink/motor_suites/actions/workflows/cmake-win32-dx11.yml/badge.svg)](https://github.com/aconstlink/motor_suites/actions/workflows/cmake-win32-dx11.yml)
[![Memory tests](https://github.com/aconstlink/motor_suites/actions/workflows/suite-memory.yml/badge.svg?branch=main)](https://github.com/aconstlink/motor_suites/actions/workflows/suite-memory.yml)

`motor_suites` contains sample applications and test scenarios for the [`motor`](https://github.com/aconstlink/motor) engine.

The repository is organized into suites that exercise individual engine layers such as application, audio, controls, format loading, geometry, graphics, math, memory, scene, tooling, and wire/data-flow systems.

Most suites are visual or manual integration tests rather than automated unit tests. They are used to validate engine behavior in realistic runtime scenarios and to provide compact examples for specific subsystems.

## Layout

- `motor/`  
  The engine repository, included as a submodule.

- `suite_*`  
  Focused sample and test applications for individual engine modules.

- `techniques/`  
  Experiments and technique-focused examples.

## Choosing an example

Start with the behavior you want to inspect. Follow each suite's CMake list
for the exact target names and dependencies.

| Topic | Where to start | How to check it |
| --- | --- | --- |
| [Application](suite_application/CMakeLists.txt) | Window lifetime and listener ownership | Run the three executables directly. |
| [Audio](suite_audio/CMakeLists.txt) | Signal generation and capture | Choose a generator, the capture helper or the visualizer. |
| [Basics](suite_basics/CMakeLists.txt) | Allocation, containers, documents and IDs | All seven examples register with CTest. |
| [Concurrency](suite_concurrent/CMakeLists.txt) | Task graphs, nested ranges and pool shutdown | Five CTests have a 30-second timeout each. |
| [Controls](suite_controls/CMakeLists.txt) | Devices and keyboard-to-controller mapping | `00_devices` and `01_input_mapping` run without a window. The other examples exercise window and MIDI input. |
| [File formats](suite_format/CMakeLists.txt) | Image, sprite sheet, Aseprite, OBJ and glTF imports | Five CTests use the supplied fixtures. The sprite sheet round trip writes into the build tree. |
| [Geometry](suite_geometry/CMakeLists.txt) | Flattened mesh attributes, convex hull and ear clipping | `00_geometry` is automated. The two 2D examples are interactive. |
| [High-level rendering](suite_gfx/README.md) | Text, sprites, primitives, postprocessing and bounding volumes | Run `gfx_bounding_volumes` with CTest. The other 14 examples open windows. |
| [Graphics API](suite_graphics/README.md) | Framebuffers, array buffers, textures, streamout and shaders | Compare the 25 examples visually. The guide includes a build command and what to look for in each window. |
| [Memory](suite_memory/CMakeLists.txt) | Ownership, container allocation and observer events | The Memory tests badge covers Windows Debug and Release with the observer on and off. Each available test runs 20 times. |

## Build

```bash
git clone --recursive https://github.com/aconstlink/motor_suites.git
cd motor_suites
cmake -S . -B build
cmake --build build
```

If the repository was cloned without submodules:

```bash
git submodule update --init --recursive
```

## Running selected checks

From the repository root, configure the parent project with testing enabled.
The following example builds three executables and runs their registered tests
with a multi-configuration generator such as Visual Studio.

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Debug --target 01_input_mapping 00_geometry 10_bounding_volumes
ctest --test-dir build -C Debug -R "^(01_input_mapping|00_geometry|gfx_bounding_volumes)$" --no-tests=error --output-on-failure
```

Use `ctest --test-dir build -C Debug -N` to list the tests in that build.
The executable `10_bounding_volumes` has the CTest name `gfx_bounding_volumes`.
For single-configuration generators set `CMAKE_BUILD_TYPE` when configuring.
Interactive examples have their own visual checks in the linked guides.

## Notes

The suites are intentionally separate from the engine repository. This keeps the engine focused while still providing a place for integration tests, visual checks, and examples that can evolve independently.
