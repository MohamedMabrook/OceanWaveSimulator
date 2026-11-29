# Ocean Wave Simulator

CS 4361.501 Computer Graphics, final project.
Poojith Sureshkumar, Anh Huy Dao, Mohamed Ibrahim

A real-time ocean in C++ / OpenGL 4.1. Three wave models (sine sum, Gerstner,
FFT/Tessendorf), Fresnel water shading with sky reflections and sun glint, a
procedural cube-map sky with a day/night cycle, foam, horizon fog and floating
buoys. The image is "shot on film": a film camera pass adds exposure, halation,
grain and the colour response of real film stocks simulated by
[spektrafilm](https://github.com/andreavolpato/spektrafilm). The main settings
can be changed live from the Controls window.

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

The shaders and `assets/` are copied next to the executable after every build, so the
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

The Controls window has the wave type, wave height, wind speed and direction,
steepness / choppiness, number of waves, wave speed, time of day, day/night
cycle, foam, fog, buoys and wireframe, plus the Camera section below.

## Film camera

The scene is rendered in linear HDR and then developed like a frame of film,
in the same order spektrafilm's camera stage uses:

1. **Exposure**: auto exposure (scene average to 18% grey) plus an EV
   compensation slider.
2. **Halation**: light that goes through the emulsion, bounces off the film
   base and comes back as a red-orange glow around highlights. Three bounces
   are added as Gaussian blurs of width 65 µm, 65·√2 µm and 65·√3 µm with
   spektrafilm's default per-layer strengths (red 0.05, green 0.015, blue 0).
3. **Grain**: for each layer, the stock's characteristic curve gives the film
   density at that exposure; the number of developed silver grains per pixel is
   binomial, which sets the density noise. That noise is turned back into
   exposure through the slope of the curve.
4. **Colour**: spektrafilm's negative → print → scan simulation for the chosen
   stock, baked into a 33³ 3D LUT (ACEScct in, sRGB out).

The **Format** setting (Super 16, 35mm, 65mm, 6x7) sets how many microns one
screen pixel covers, so smaller formats get bigger halation and coarser grain,
as with real film.

| Stock | Print |
|---|---|
| Kodak Portra 400 | Kodak Portra Endura |
| Kodak Ektar 100 | Kodak Portra Endura |
| Kodak Gold 200 | Kodak Portra Endura |
| Fujifilm Pro 400H | Fujifilm Crystal Archive Type II |
| Kodak Vision3 250D | Kodak 2383 |
| Kodak Vision3 500T | Kodak 2383 |

Untick **Film (spektrafilm)** to compare against a plain ACES tone map.

| Film off | Portra 400, 35mm | Vision3 500T, Super 16 |
|---|---|---|
| ![](docs/13_film_off.png) | ![](docs/14_film_portra400_35mm.png) | ![](docs/15_film_vision3_500t_super16.png) |

### Rebuilding the film data (optional)

The baked files are already in `assets/film/`. To regenerate them or add
stocks, install spektrafilm (needs Python 3.13) and run the bake script from
the project root:

```
pip install git+https://github.com/andreavolpato/spektrafilm
python tools/bake_film.py
```

Edit the `STOCKS` list in `tools/bake_film.py` to choose stocks. Each stock
folder gets `lut.cube`, `curve.txt` (density curves from the stock profile),
spektrafilm's `README.md` and `LICENSE.txt`.

## Command-line options

These are mostly for taking repeatable screenshots:

```
OceanSim --capture out.png [--frames 30] [--time 5] [--tod 17.5]
         [--mode sine|gerstner|fft] [--preset calm|moderate|storm]
         [--cam x y z yaw pitch] [--view 0-3] [--wire] [--hide-ui]
         [--size 1600 900]
         [--stock kodak_portra_400] [--format 0-3] [--ev 0.5]
         [--nofilm] [--nohalation] [--nograin]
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
  Film.*          HDR target, halation blurs, grain noise, film LUT loading
  Shader.*        GLSL loader with #include support and hot reload
  Camera.h        free-look camera
shaders/
  ocean.vert/frag water surface
  waves.glsl      Gerstner sum shared by both ocean stages
  sky_gen.frag    sky model rendered into the cube map
  skybox.frag     background pass
  buoy.vert/frag  buoy shading
  film.frag       exposure, halation, grain and film LUT
  blur.frag       separable Gaussian blur (halation bounces)
  common.glsl     tone mapping and noise
assets/film/      film-stock LUTs and density curves baked from spektrafilm
tools/            bake_film.py, regenerates assets/film
external/         glad (OpenGL 4.1 core loader), stb_image_write
docs/             screenshots used in the report
```

## Credits

- Film simulation: **spektrafilm** by Andrea Volpato,
  <https://github.com/andreavolpato/spektrafilm>. The film-stock LUTs and
  density curves in `assets/film/` are generated with spektrafilm and are
  licensed under **CC BY-SA 4.0** (see `assets/film/*/LICENSE.txt`). They are
  unmodified bakes; only the file names were changed. The halation and grain
  shaders follow spektrafilm's published models and default parameters.
- GLFW, GLM, Dear ImGui, GLAD and stb_image_write under their own licences.
