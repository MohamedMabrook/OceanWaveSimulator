# Ocean Wave Simulator

CS 4361.501 Computer Graphics, final project.
Poojith Sureshkumar, Anh Huy Dao, Mohamed Ibrahim

A real-time ocean in C++ / OpenGL 4.1. Three wave models (sine sum, Gerstner,
FFT/Tessendorf), Fresnel water shading with sky reflections and sun glint, a
procedural cube-map sky with a day/night cycle, foam, horizon fog and floating
buoys. Everything can be changed live from the side panel.

![sunset](docs/02_gerstner_sunset.png)

## Requirements

- CMake 3.16 or newer
- A C++17 compiler (Visual Studio 2019/2022/2026, GCC 9+, or Clang 10+)
- A GPU and driver that support OpenGL 4.1 (any GPU from the last ~10 years)
- An internet connection the first time you configure. CMake downloads GLFW 3.4,
  GLM 1.0.1 and Dear ImGui 1.91.8 into the build folder. GLAD and
  `stb_image_write.h` are already included in `external/`.

## Build and run

### Windows (Visual Studio)

```
cmake -S . -B build
cmake --build build --config Release
build\Release\OceanSim.exe
```

You can also open `build\OceanWaveSimulator.sln` in Visual Studio, pick
**Release**, and press F5. `OceanSim` is already set as the startup project.

### Linux

```
sudo apt install build-essential cmake xorg-dev libgl1-mesa-dev   # Ubuntu/Debian
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/OceanSim
```

On Wayland-only systems GLFW may also need `libwayland-dev libxkbcommon-dev`.

### macOS

```
xcode-select --install
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/OceanSim
```

The shaders are copied next to the executable after every build, so the
`build/Release` (or `build`) folder can be moved anywhere and still run. If the
program says it cannot find shaders, run it from the project root.

## Controls

| Input | Action |
|---|---|
| Hold right mouse | Look around |
| W A S D | Move |
| Q / E (or Ctrl / Space) | Down / up |
| Shift | Move 5x faster |
| Mouse wheel | Change fly speed |
| 1 / 2 / 3 | Sine / Gerstner / FFT waves |
| P | Pause the waves |
| F | Wireframe |
| H | Hide the panel |
| R | Reset the camera |
| F5 | Reload shaders from disk |
| F12 | Save a screenshot to `screenshots/` |
| Esc | Quit |

The panel on the left has the rest: wind speed and direction, wave height,
steepness, wave count, FFT resolution and patch size, water colours, glint,
foam, time of day, day/night cycle, clouds, fog, exposure, buoys, grid
resolution, and debug views (normals, Fresnel term, foam mask).

## Command-line options

These are mostly for taking repeatable screenshots:

```
OceanSim --capture out.png [--frames 30] [--time 5] [--tod 17.5]
         [--mode sine|gerstner|fft] [--preset calm|moderate|storm]
         [--cam x y z yaw pitch] [--view 0-3] [--wire] [--hide-ui]
         [--size 1600 900]
```

`--capture` renders a fixed number of frames with a fixed time step, saves the
image and exits. It also prints the average frame time.

## Project layout

```
src/
  main.cpp        window, render loop, input, UI panel, screenshots
  OceanGrid.*     camera-following grid mesh (dense near the camera)
  Waves.*         sine / Gerstner wave set + CPU evaluation
  FFTOcean.*      Phillips spectrum, CPU inverse FFT, displacement textures
  Sky.*           sun/moon position, procedural cube-map sky, background pass
  Buoys.*         lathe-built buoy mesh and buoyancy following the waves
  Shader.*        GLSL loader with #include support and hot reload
  Camera.h        free-look camera
shaders/
  ocean.vert/frag water surface
  waves.glsl      Gerstner sum shared by both ocean stages
  sky_gen.frag    sky model rendered into the cube map
  skybox.frag     background pass
  buoy.vert/frag  buoy shading
  common.glsl     tone mapping and noise
external/         glad (OpenGL 4.1 core loader), stb_image_write
docs/             screenshots used in the report
```
