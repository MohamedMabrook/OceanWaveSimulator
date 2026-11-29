# Ocean Wave Simulator — Final Report

**CS 4361.501 Computer Graphics, Fall 2026**
**Team:** Poojith Sureshkumar, Anh Huy Dao, Mohamed Ibrahim
**Demo video:** _add YouTube link here_

![Gerstner waves at sunset](docs/02_gerstner_sunset.png)

## 1. Problem summary

We built a real-time 3D ocean: an animated water surface that you can fly over,
lit by a sky that changes with the time of day. Water is a good graphics
problem because it is always moving and almost all of what you see on it is
reflected light, so it only looks right when geometry, normals, reflection and
lighting all agree. The project let us use most of the course in one program:
mesh generation, vertex and fragment shaders, analytic normals, illumination
models, cube-map texturing, viewing and projection, and animation.

## 2. Description of work

### 2.1 Water mesh
The surface is one indexed triangle grid (768 × 768 cells by default, about
1.2 million triangles) that follows the camera. A uniform grid was not
workable: small enough cells near the camera meant the grid ended a few hundred
metres away. Instead each grid coordinate *u* ∈ [−1, 1] is remapped as

    x = sign(u) · (c·|u| + (R − c)·|u|⁶)

which gives ~0.4 m cells under the camera and reaches R = 12 km at the edge.
Each vertex also stores its local cell size. The grid origin snaps to whole
cells as the camera moves so the near vertices do not "swim".

### 2.2 Wave models
All three can be switched at runtime (keys 1/2/3).

* **Sine sum.** Up to 16 sine waves, generated from the wind: the longest
  wavelength comes from the Pierson–Moskowitz peak (λ ≈ 0.88 U²), shorter waves
  are spaced geometrically below it, directions are spread around the wind, and
  speeds follow deep-water dispersion ω = √(g k).
* **Gerstner waves.** Same wave set, but each water particle also moves
  horizontally (x += Q·A·D·cos θ), which sharpens crests and flattens troughs.
  Q is divided by k·A·N so the surface never loops over itself.
  Normals are exact, not finite differences: we differentiate the parametric
  surface P(x₀, z₀) to get the tangent dP/dx₀ and binormal dP/dz₀ and take their
  cross product. The same derivatives give the Jacobian of the horizontal
  motion, which drops below 1 where the crest pinches, and that is where foam
  goes.
* **FFT ocean (Tessendorf).** A Phillips spectrum is sampled once with Gaussian
  random numbers. Every frame it is advanced in time and transformed back to a
  height field with an inverse 2D FFT that we wrote ourselves (radix-2,
  iterative). We pack two real fields into each complex transform, so 4 FFTs
  give height, horizontal displacement (x, z), slopes and the Jacobian terms.
  The four transforms run on 4 CPU threads. The results go into two tiling
  RGBA32F textures that the vertex shader (displacement) and fragment shader
  (normals, foam) sample. The spectrum is scaled so the significant wave height
  matches the wind speed (Hs ≈ 0.21 U²/g).

### 2.3 Shading
The fragment shader recomputes the normal per pixel (from the Gerstner sum or
the FFT slope texture), adds a small noise-based ripple layer, then:

* **Fresnel** with Schlick's approximation, F₀ = 0.02 for air to water.
* **Reflection** of the sky cube map along the reflected view ray
  (`R.y` is mirrored so it never samples below the horizon). Distant pixels use
  blurrier mip levels.
* **Water body colour**: a deep colour lit by the sky, plus a scattering term
  that brightens wave crests when they are backlit by the sun.
* **Sun glint**: energy-normalised Blinn-Phong lobe with Fresnel at the half
  vector.
* **Foam** where the Jacobian is low, broken up with fractal noise.
* **Exponential-squared fog** towards the sky colour at the horizon in the view
  direction, so the far edge of the grid disappears into the sky.
* **ACES tone mapping** and gamma, since the sky and sun are HDR.

### 2.4 Sky and day/night cycle
The sky is a 512² RGBA16F cube map that is re-rendered every frame from a
procedural model: zenith/horizon gradient, warm band at sunrise/sunset, sun
glow and disk, moon, stars, and drifting fBm clouds. Rendering it into a cube
map (instead of drawing the sky only on the background) means the water
reflects exactly the sky you see, including the sunset and the night sky. The
background pass turns each pixel back into a world-space ray with the inverse
view-projection matrix and samples the same cube map. Time of day moves the
sun along a tilted arc; at night the moon becomes the light source.

### 2.5 Camera, UI and buoys
* Free-look camera (right mouse + WASD/QE) with `lookAt` view and perspective
  projection matrices. It is kept above the water by sampling the surface
  height on the CPU (a few fixed-point steps undo the horizontal displacement).
* Dear ImGui "Controls" window for the wave type, wave height, wind speed and
  direction, steepness, number of waves, wave speed, time of day, foam, fog,
  buoys and wireframe. Debug views (normals, Fresnel, foam mask) are available
  from the command line (`--view 1/2/3`).
* Floating buoys built with a lathe (a revolved 2D profile). Each one is tied
  to a water particle and follows its orbit using the CPU copy of the wave
  functions; height and tilt are eased so they feel heavy. Their lamps flash at
  night.

### 2.6 Dead ends and challenges
* **Ripples as more sine waves.** Our first close-up detail layer was 4, then 7
  short sine waves on the normal only. Both versions made a clear diamond
  pattern on the water. We replaced them with the gradient of two layers of
  drifting value noise, which has no visible repetition.
* **The whole ocean turned black at sunset.** The water was black only for
  some sun directions. The cause was `pow()` of a value like −1e−8 (a rounded
  dot product) in the sky shader, which returns NaN. One NaN texel in the cube
  map spread to every mip level through mipmap generation, and the water reads
  a high mip level for its ambient light, so every water pixel became NaN.
  Clamping the inputs fixed it.
* **FFT storm looked calm.** The measured wave height was right (Hs ≈ 6.9 m)
  but the sea looked smooth, because a 128² grid over a 600 m tile cannot hold
  waves shorter than ~9 m. We moved to 256² over 420 m.
* **Tuning the Phillips amplitude constant.** The usual constant depends on
  grid size and FFT normalisation, so every change broke the look. Normalising
  the spectrum to a target significant wave height made it predictable.
* **Aliasing far away.** Short waves on the coarse far grid turned into
  shimmering noise. Each wave now fades out when its wavelength is under about
  two grid cells (vertex shader) or two pixel footprints (fragment shader),
  and the FFT textures are sampled from mip levels matched to the cell size.
* **FFT on the CPU instead of the GPU.** A compute-shader FFT needs OpenGL 4.3,
  which macOS does not support, so we kept OpenGL 4.1 and did the FFT on the
  CPU with threads. It costs about 6–7 ms per update at 256², 1 ms at 128².

## 3. Results

Measured on an RTX 5070 at 1600 × 900, 4× MSAA, vsync off, 768² grid:

| Mode | Avg. frame time | Notes |
|---|---|---|
| Sine sum (12 waves) | 6.9 ms (~145 fps) | |
| Gerstner (12 waves) | 6.9 ms (~145 fps) | |
| FFT 256² | 7.3 ms (~135 fps) | CPU FFT + upload 6.6 ms |
| FFT 256², storm | 7.4 ms (~135 fps) | Hs = 6.9 m |

| | |
|---|---|
| ![](docs/01_gerstner_afternoon.png) Gerstner, afternoon | ![](docs/03_sine_sum.png) Sine sum (Q = 0), same waves |
| ![](docs/04_fft_moderate.png) FFT ocean, moderate wind | ![](docs/05_fft_storm.png) FFT ocean, storm preset |
| ![](docs/06_gerstner_storm.png) Gerstner, storm, crest foam | ![](docs/07_night.png) Night: moonlight, stars, buoy lamps |
| ![](docs/08_wireframe.png) Wireframe of the camera grid | ![](docs/09_normals.png) Per-pixel normals |
| ![](docs/10_fresnel.png) Fresnel term | ![](docs/11_foam_mask.png) Foam mask from the Jacobian |

![UI panel](docs/12_ui_panel.png)

## 4. Analysis

| Goal | Status |
|---|---|
| 1. Animated ocean surface | Done |
| 2. Gerstner waves with computed normals | Done — analytic, per pixel |
| 3. Fresnel, sky reflection, specular | Done |
| 4. Free-look camera | Done |
| 5. UI panel for wave parameters | Done |
| Stretch: foam on crests | Done (Jacobian-based, both Gerstner and FFT) |
| Stretch: day/night cycle | Done (sun, moon, stars, lighting) |
| Stretch: floating object | Done (buoys) |
| Stretch: FFT ocean | Done, on the CPU rather than the GPU |

We met all five core goals and all four stretch goals. Where we fell short:

* The FFT runs on the CPU. It is fast enough for 256², but 512² would not be
  real-time; a GPU compute version would fix that.
* The FFT tile repeats every few hundred metres. Fog hides most of it, but
  you can see it from high up. Blending two tile sizes would help.
* There is no refraction or shoreline, and objects are not reflected in the
  water (only the sky is).
* The buoys follow the water but do not push back on it (one-way coupling).
