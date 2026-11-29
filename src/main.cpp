// Ocean Wave Simulator - CS 4361 final project
//
// Real-time ocean surface: sine / Gerstner / FFT (Tessendorf) waves on a
// camera-following grid, Fresnel + sky-reflection + Blinn-Phong shading,
// procedural cube-map sky with a day/night cycle, foam, fog and floating buoys.

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "Buoys.h"
#include "Camera.h"
#include "FFTOcean.h"
#include "Film.h"
#include "OceanGrid.h"
#include "Shader.h"
#include "Sky.h"
#include "Waves.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
// ask hybrid-GPU laptops for the discrete GPU
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Settings shown in the panel
// ---------------------------------------------------------------------------
enum WaveModel { kSine = 0, kGerstner = 1, kFFT = 2 };

struct Settings {
    int model = kGerstner;
    WaveParams waves;
    float timeScale = 1.0f;
    bool paused = false;

    int fftRes = 2;  // index into kFftSizes
    float fftPatch = 260.0f;
    float fftChop = 1.2f;

    float timeOfDay = 16.8f;
    float sunAzimuth = 20.0f;  // sets in front of the starting camera
    bool dayCycle = false;
    float cycleSpeed = 0.4f;  // in-game hours per real second

    float exposure = 1.0f;
    float specular = 1.0f;
    float shininess = 700.0f;
    glm::vec3 deepColor{0.006f, 0.040f, 0.065f};
    glm::vec3 scatterColor{0.010f, 0.17f, 0.15f};
    float foam = 0.8f;
    float foamThreshold = 0.55f;
    float ripples = 1.0f;

    float clouds = 0.45f;
    float cloudSpeed = 1.0f;
    float fog = 0.00030f;

    bool buoys = true;
    int buoyCount = 6;
    int gridRes = 1;  // index into kGridSizes
    bool wireframe = false;
    int view = 0;
    bool vsync = true;
    bool showUI = true;

    FilmSettings film;
};

const int kFftSizes[] = {64, 128, 256};
const int kGridSizes[] = {512, 768, 1024};

void applyPreset(Settings& s, int preset)
{
    switch (preset) {
    case 0:  // calm
        s.waves.windSpeed = 4.5f; s.waves.height = 0.8f; s.waves.choppiness = 0.45f;
        s.fftChop = 0.8f; s.fftPatch = 160.0f; s.clouds = 0.25f; s.foam = 0.4f;
        break;
    case 1:  // moderate
        s.waves.windSpeed = 9.0f; s.waves.height = 1.0f; s.waves.choppiness = 0.7f;
        s.fftChop = 1.2f; s.fftPatch = 260.0f; s.clouds = 0.45f; s.foam = 0.8f;
        break;
    case 2:  // storm
        s.waves.windSpeed = 16.0f; s.waves.height = 1.25f; s.waves.choppiness = 0.95f;
        s.fftChop = 1.35f; s.fftPatch = 420.0f; s.clouds = 0.85f; s.foam = 1.0f;
        break;
    }
}

// ---------------------------------------------------------------------------
// Command line (used for scripted screenshots)
// ---------------------------------------------------------------------------
struct Options {
    std::string capturePath;
    int captureFrames = 30;
    float startTime = 0.0f;
    bool hideUI = false;
    bool customCam = false;
    glm::vec3 camPos{0.0f};
    float camYaw = 0, camPitch = 0;
    int width = 1600, height = 900;
    std::string stock;
};

void parseArgs(int argc, char** argv, Settings& s, Options& o)
{
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](void) -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
        if (a == "--capture") o.capturePath = next();
        else if (a == "--frames") o.captureFrames = std::max(2, std::atoi(next()));
        else if (a == "--time") o.startTime = float(std::atof(next()));
        else if (a == "--tod") s.timeOfDay = float(std::atof(next()));
        else if (a == "--hide-ui") o.hideUI = true;
        else if (a == "--size") { o.width = std::atoi(next()); o.height = std::atoi(next()); }
        else if (a == "--mode") {
            std::string m = next();
            s.model = (m == "sine") ? kSine : (m == "fft") ? kFFT : kGerstner;
        } else if (a == "--preset") {
            std::string p = next();
            applyPreset(s, p == "calm" ? 0 : p == "storm" ? 2 : 1);
        } else if (a == "--view") s.view = std::atoi(next());
        else if (a == "--wire") s.wireframe = true;
        else if (a == "--nofilm") s.film.enabled = false;
        else if (a == "--stock") o.stock = next();
        else if (a == "--format") s.film.format = std::atoi(next());
        else if (a == "--ev") s.film.exposureEV = float(std::atof(next()));
        else if (a == "--nohalation") s.film.halation = false;
        else if (a == "--nograin") s.film.grain = false;
        else if (a == "--cam") {
            o.customCam = true;
            o.camPos.x = float(std::atof(next()));
            o.camPos.y = float(std::atof(next()));
            o.camPos.z = float(std::atof(next()));
            o.camYaw = float(std::atof(next()));
            o.camPitch = float(std::atof(next()));
        }
    }
}

// ---------------------------------------------------------------------------
// The application
// ---------------------------------------------------------------------------
struct App {
    GLFWwindow* window = nullptr;
    Settings s;
    Options opt;
    Camera cam;

    OceanGrid grid;
    WaveSet waves;
    FFTOcean fft;
    Sky sky;
    Buoys buoys;
    Shader ocean;
    FilmPass film;
    SkyState skyState;

    double simTime = 0.0;
    double cloudTime = 0.0;
    float fps = 0.0f, frameMs = 0.0f;

    bool looking = false;
    double lastMouseX = 0, lastMouseY = 0;
    bool wantScreenshot = false;
    bool capturing = false;
    int frameCount = 0;
    double captureStart = 0.0;

    WaveParams lastWaves{};
    int lastModel = -1;
    int builtGrid = -1;

    void message(const std::string& m)
    {
        std::printf("%s\n", m.c_str());
    }

    void resetCamera()
    {
        cam = Camera();
        if (opt.customCam) {
            cam.pos = opt.camPos;
            cam.yaw = opt.camYaw;
            cam.pitch = opt.camPitch;
        }
    }

    // CPU surface sample for the active model (used by buoys and the camera)
    void sampleSurface(glm::vec2 x0, glm::vec3& disp, glm::vec3& n) const
    {
        if (s.model == kFFT) {
            disp = fft.displacement(x0);
            n = fft.normal(x0);
        } else {
            disp = waves.displacement(x0, float(simTime));
            n = waves.normal(x0, float(simTime));
        }
    }

    float surfaceHeightAt(glm::vec2 p) const
    {
        // invert the horizontal displacement with a few fixed-point steps
        glm::vec2 x0 = p;
        glm::vec3 d, n;
        for (int i = 0; i < 4; ++i) {
            sampleSurface(x0, d, n);
            x0 = p - glm::vec2(d.x, d.z);
        }
        sampleSurface(x0, d, n);
        return d.y;
    }

    bool reloadShaders()
    {
        bool ok = ocean.reload();
        ok = sky.reloadShaders() && ok;
        ok = buoys.reloadShader() && ok;
        ok = film.reloadShaders() && ok;
        return ok;
    }

    void syncSimulation()
    {
        if (builtGrid != s.gridRes) {
            grid.build(kGridSizes[s.gridRes], 12000.0f, 0.4f * 768.0f / kGridSizes[s.gridRes]);
            builtGrid = s.gridRes;
        }

        bool wavesChanged = std::memcmp(&lastWaves, &s.waves, sizeof(WaveParams)) != 0;
        if (wavesChanged || lastModel != s.model) {
            waves.generate(s.waves, s.model == kSine);
            lastWaves = s.waves;
            lastModel = s.model;
        }

        if (s.model == kFFT) {
            FFTParams p;
            p.N = kFftSizes[s.fftRes];
            p.patch = s.fftPatch;
            p.windSpeed = s.waves.windSpeed;
            p.windDir = s.waves.windDir;
            p.height = s.waves.height;
            p.choppiness = s.fftChop;
            p.seed = s.waves.seed;
            fft.configure(p);
            fft.update(float(simTime));
        }
    }

    void onKey(int key, int action, int mods)
    {
        if (action != GLFW_PRESS) return;
        if (ImGui::GetIO().WantCaptureKeyboard) return;
        switch (key) {
        case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(window, 1); break;
        case GLFW_KEY_H: s.showUI = !s.showUI; break;
        case GLFW_KEY_P: s.paused = !s.paused; break;
        case GLFW_KEY_F: s.wireframe = !s.wireframe; break;
        case GLFW_KEY_R: resetCamera(); break;
        case GLFW_KEY_1: s.model = kSine; break;
        case GLFW_KEY_2: s.model = kGerstner; break;
        case GLFW_KEY_3: s.model = kFFT; break;
        case GLFW_KEY_F5: message(reloadShaders() ? "shaders reloaded" : "shader reload failed, see console"); break;
        case GLFW_KEY_F12: wantScreenshot = true; break;
        default: break;
        }
    }

    void handleInput(float dt)
    {
        ImGuiIO& io = ImGui::GetIO();
        double mx, my;
        glfwGetCursorPos(window, &mx, &my);

        bool rmb = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        if (rmb && !looking && !io.WantCaptureMouse) {
            looking = true;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            glfwGetCursorPos(window, &mx, &my);
            lastMouseX = mx;
            lastMouseY = my;
        } else if (!rmb && looking) {
            looking = false;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
        if (looking) {
            cam.rotate(float(mx - lastMouseX), float(my - lastMouseY));
            lastMouseX = mx;
            lastMouseY = my;
        }

        if (!io.WantCaptureKeyboard || looking) {
            auto down = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS; };
            glm::vec3 move(0.0f);
            glm::vec3 fwd = cam.forward();
            glm::vec3 right = cam.right();
            if (down(GLFW_KEY_W)) move += fwd;
            if (down(GLFW_KEY_S)) move -= fwd;
            if (down(GLFW_KEY_D)) move += right;
            if (down(GLFW_KEY_A)) move -= right;
            if (down(GLFW_KEY_E) || down(GLFW_KEY_SPACE)) move.y += 1.0f;
            if (down(GLFW_KEY_Q) || down(GLFW_KEY_LEFT_CONTROL)) move.y -= 1.0f;
            float speed = cam.speed * (down(GLFW_KEY_LEFT_SHIFT) ? 5.0f : 1.0f);
            if (glm::length(move) > 0.0f) cam.pos += glm::normalize(move) * speed * dt;
        }

        // stay above the water
        float h = surfaceHeightAt(glm::vec2(cam.pos.x, cam.pos.z));
        cam.pos.y = std::max(cam.pos.y, h + 1.2f);
    }

    void drawUI()
    {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Once);
        ImGui::Begin("Controls", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("FPS: %.0f", fps);

        const char* models[] = {"Sine", "Gerstner", "FFT"};
        ImGui::Combo("Wave type", &s.model, models, 3);
        ImGui::SliderFloat("Wave height", &s.waves.height, 0.0f, 2.5f);
        ImGui::SliderFloat("Wind speed", &s.waves.windSpeed, 2.0f, 22.0f);
        ImGui::SliderFloat("Wind direction", &s.waves.windDir, 0.0f, 360.0f);
        if (s.model == kGerstner)
            ImGui::SliderFloat("Steepness", &s.waves.choppiness, 0.0f, 1.0f);
        if (s.model == kFFT)
            ImGui::SliderFloat("Choppiness", &s.fftChop, 0.0f, 2.5f);
        else
            ImGui::SliderInt("Number of waves", &s.waves.count, 1, kMaxWaves);
        ImGui::SliderFloat("Wave speed", &s.timeScale, 0.0f, 3.0f);
        ImGui::Checkbox("Pause", &s.paused);

        ImGui::Separator();
        ImGui::SliderFloat("Time of day", &s.timeOfDay, 0.0f, 24.0f);
        ImGui::Checkbox("Day/night cycle", &s.dayCycle);
        ImGui::SliderFloat("Foam", &s.foam, 0.0f, 1.5f);
        ImGui::SliderFloat("Fog", &s.fog, 0.0f, 0.0015f, "%.5f");
        ImGui::Checkbox("Buoys", &s.buoys);
        ImGui::Checkbox("Wireframe", &s.wireframe);

        ImGui::Separator();
        ImGui::Text("Camera");
        ImGui::Checkbox("Film (spektrafilm)", &s.film.enabled);
        if (s.film.enabled && film.stockCount() > 0) {
            ImGui::Combo("Film stock", &s.film.stock,
                         [](void* p, int i) { return static_cast<FilmPass*>(p)->stockLabel(i); },
                         &film, film.stockCount());
            const char* formats[8];
            for (int i = 0; i < kFilmFormatCount; ++i) formats[i] = kFilmFormats[i].name;
            ImGui::Combo("Format", &s.film.format, formats, kFilmFormatCount);
        }
        ImGui::Checkbox("Auto exposure", &s.film.autoExposure);
        ImGui::SliderFloat("Exposure (EV)", &s.film.exposureEV, -4.0f, 4.0f);
        if (s.film.enabled) {
            ImGui::Checkbox("Halation", &s.film.halation);
            ImGui::SameLine();
            ImGui::SliderFloat("##halation", &s.film.halationAmount, 0.0f, 5.0f);
            ImGui::Checkbox("Grain", &s.film.grain);
            ImGui::SameLine(0, 22);
            ImGui::SliderFloat("##grain", &s.film.grainAmount, 0.0f, 3.0f);
        }

        ImGui::Separator();
        ImGui::Text("Right mouse + WASD to fly, Q/E down/up");
        ImGui::End();
    }

    void saveScreenshot(const std::string& path, int w, int h)
    {
        std::vector<unsigned char> px(size_t(w) * h * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        stbi_flip_vertically_on_write(1);
        fs::path p(path);
        if (p.has_parent_path()) fs::create_directories(p.parent_path());
        if (stbi_write_png(path.c_str(), w, h, 3, px.data(), w * 3))
            message("saved " + path);
        else
            message("could not write " + path);
    }

    void render(int fbw, int fbh)
    {
        float aspect = fbh > 0 ? float(fbw) / float(fbh) : 1.0f;
        glm::mat4 view = cam.view();
        glm::mat4 proj = cam.projection(aspect);
        glm::mat4 viewProj = proj * view;

        // sky cube map for this frame
        skyState = computeSkyState(s.timeOfDay, s.sunAzimuth);
        skyState.cloudCover = s.clouds;
        skyState.cloudTime = float(cloudTime);
        sky.render(skyState);

        // the scene is rendered in linear HDR and then "shot on film"
        film.beginScene(fbw, fbh);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);

        // brighten the night a little so the scene stays readable
        float exposure = s.exposure * (1.0f + 3.0f * skyState.night);

        // ocean
        float snap = grid.centerSpacing() * 2.0f;
        glm::vec2 origin(std::floor(cam.pos.x / snap) * snap, std::floor(cam.pos.z / snap) * snap);

        ocean.use();
        ocean.set("uViewProj", viewProj);
        ocean.set("uGridOrigin", origin);
        ocean.set("uGridExtent", grid.extent());
        ocean.set("uMode", s.model);
        ocean.set("uView", s.view);
        ocean.set("uTime", float(simTime));
        ocean.set("uCamPos", cam.pos);
        waves.upload(ocean);

        ocean.set("uSky", 0);
        ocean.set("uFftDisp", 1);
        ocean.set("uFftSlope", 2);
        ocean.set("uSkyMaxLod", float(sky.mipLevels() - 1));
        ocean.set("uFftPatch", fft.patchSize());
        ocean.set("uFftTexel", fft.patchSize() / float(std::max(fft.size(), 1)));
        ocean.set("uFftChop", s.fftChop);

        ocean.set("uLightDir", skyState.lightDir);
        ocean.set("uLightColor", skyState.lightColor);
        ocean.set("uDeepColor", s.deepColor);
        ocean.set("uScatterColor", s.scatterColor);
        ocean.set("uSpecular", s.specular);
        ocean.set("uShininess", s.shininess);
        ocean.set("uFoam", s.foam);
        ocean.set("uFoamThreshold", s.foamThreshold);
        ocean.set("uRipples", s.ripples);
        ocean.set("uFogDensity", s.fog);
        ocean.set("uExposure", exposure);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, sky.cubemap());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, fft.displacementTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, fft.slopeTexture());
        glActiveTexture(GL_TEXTURE0);

        if (s.wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        grid.draw();

        // buoys
        if (s.buoys) {
            Shader& bs = buoys.shader();
            bs.use();
            bs.set("uViewProj", viewProj);
            bs.set("uCamPos", cam.pos);
            bs.set("uSky", 0);
            bs.set("uSkyMaxLod", float(sky.mipLevels() - 1));
            bs.set("uLightDir", skyState.lightDir);
            bs.set("uLightColor", skyState.lightColor);
            bs.set("uNight", skyState.night);
            bs.set("uFogDensity", s.fog);
            bs.set("uExposure", exposure);
            buoys.draw(float(glfwGetTime()));
        }
        if (s.wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        if (s.view == 0) sky.drawBackground(glm::inverse(viewProj), cam.pos, exposure);

        film.endScene();
        int mode = (s.view != 0) ? 2 : (s.film.enabled ? 0 : 1);
        film.present(s.film, mode, frameCount);
    }

    int run(int argc, char** argv)
    {
        parseArgs(argc, argv, s, opt);
        capturing = !opt.capturePath.empty();
        if (capturing && opt.hideUI) s.showUI = false;

        // find the shader folder: next to the exe, then the source tree
        fs::path exeDir = fs::absolute(fs::path(argv[0])).parent_path();
        for (const fs::path& cand : {exeDir / "shaders", fs::path(OCEAN_SHADER_DIR), fs::path("shaders")}) {
            if (fs::exists(cand / "ocean.frag")) {
                g_shaderDir = cand.string();
                break;
            }
        }
        std::string filmDir = "assets/film";
        for (const fs::path& cand : {exeDir / "assets" / "film", fs::path(OCEAN_ASSET_DIR) / "film"}) {
            if (fs::exists(cand / "stocks.txt")) {
                filmDir = cand.string();
                break;
            }
        }

        if (!glfwInit()) {
            std::fprintf(stderr, "glfwInit failed\n");
            return 1;
        }
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        window = glfwCreateWindow(opt.width, opt.height, "Ocean Wave Simulator", nullptr, nullptr);
        if (!window) {
            std::fprintf(stderr, "could not create an OpenGL 4.1 window\n");
            glfwTerminate();
            return 1;
        }
        glfwMakeContextCurrent(window);
        glfwSwapInterval(capturing ? 0 : 1);
        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
            std::fprintf(stderr, "gladLoadGL failed\n");
            return 1;
        }
        std::printf("OpenGL %s | %s\n", (const char*)glGetString(GL_VERSION),
                    (const char*)glGetString(GL_RENDERER));
        std::printf("shaders: %s\n", g_shaderDir.c_str());

        glfwSetWindowUserPointer(window, this);
        glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int, int action, int mods) {
            static_cast<App*>(glfwGetWindowUserPointer(w))->onKey(key, action, mods);
        });
        glfwSetScrollCallback(window, [](GLFWwindow* w, double, double dy) {
            App* app = static_cast<App*>(glfwGetWindowUserPointer(w));
            if (!ImGui::GetIO().WantCaptureMouse)
                app->cam.speed = std::clamp(app->cam.speed * (dy > 0 ? 1.15f : 1.0f / 1.15f), 2.0f, 120.0f);
        });

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui_ImplGlfw_InitForOpenGL(window, true);  // chains the callbacks above
        ImGui_ImplOpenGL3_Init("#version 410 core");

        glEnable(GL_MULTISAMPLE);
        bool ok = ocean.load("ocean.vert", "ocean.frag");
        ok = sky.init(512) && ok;
        ok = buoys.init() && ok;
        ok = film.init(filmDir) && ok;
        if (!opt.stock.empty() && film.findStock(opt.stock) >= 0) s.film.stock = film.findStock(opt.stock);
        if (!ok) {
            std::fprintf(stderr, "shader setup failed (looked in %s)\n", g_shaderDir.c_str());
            return 1;
        }
        buoys.scatter(s.buoyCount, glm::vec2(0.0f), 3);
        resetCamera();

        simTime = opt.startTime;
        cloudTime = opt.startTime;
        double last = glfwGetTime();

        while (!glfwWindowShouldClose(window)) {
            glfwPollEvents();
            double now = glfwGetTime();
            float dt = capturing ? 1.0f / 60.0f : float(std::min(now - last, 0.1));
            last = now;

            frameMs = dt * 1000.0f;
            fps = fps <= 0.0f ? 1.0f / std::max(dt, 1e-4f) : fps * 0.95f + 0.05f / std::max(dt, 1e-4f);

            if (!s.paused) simTime += dt * s.timeScale;
            cloudTime += dt * s.cloudSpeed;
            if (s.dayCycle) s.timeOfDay = std::fmod(s.timeOfDay + dt * s.cycleSpeed, 24.0f);

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();

            syncSimulation();
            if (!capturing) handleInput(dt);
            if (s.buoys) {
                buoys.update(dt, [this](glm::vec2 x0, glm::vec3& d, glm::vec3& n) { sampleSurface(x0, d, n); });
            }

            int fbw, fbh;
            glfwGetFramebufferSize(window, &fbw, &fbh);
            if (fbw > 0 && fbh > 0) render(fbw, fbh);

            if (s.showUI) drawUI();
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            ++frameCount;
            if (frameCount == 1) captureStart = glfwGetTime();
            if (capturing && frameCount >= opt.captureFrames) {
                if (s.model == kFFT)
                    std::printf("fft: %.2f ms, Hs %.2f m, min J %.2f\n", fft.lastUpdateMs(),
                                4.0f * fft.rmsHeight(), fft.minJacobian());
                std::printf("avg frame (vsync off): %.2f ms over %d frames\n",
                            1000.0 * (glfwGetTime() - captureStart) / (frameCount - 1), frameCount - 1);
                saveScreenshot(opt.capturePath, fbw, fbh);
                glfwSetWindowShouldClose(window, 1);
            }
            if (wantScreenshot) {
                wantScreenshot = false;
                char name[64];
                std::time_t t = std::time(nullptr);
                std::strftime(name, sizeof(name), "screenshots/ocean_%Y%m%d_%H%M%S.png", std::localtime(&t));
                saveScreenshot(name, fbw, fbh);
            }

            glfwSwapBuffers(window);
        }

        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 0;
    }
};

int main(int argc, char** argv)
{
    // Heap-allocated and intentionally not deleted: its GL objects would be
    // destroyed after the context is gone. The OS frees everything on exit.
    App* app = new App();
    return app->run(argc, argv);
}
