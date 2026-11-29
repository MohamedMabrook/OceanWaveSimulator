#pragma once

#include "Shader.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

// Film-camera settings, modelled on spektrafilm's CameraParams / halation /
// grain parameters (defaults are spektrafilm's defaults).
struct FilmSettings {
    bool enabled = true;
    int stock = 0;
    int format = 1;              // index into kFilmFormats
    bool autoExposure = true;
    float exposureEV = 0.0f;     // exposure compensation
    bool halation = true;
    float halationAmount = 1.0f;
    bool grain = true;
    float grainAmount = 1.0f;
};

struct FilmFormat {
    const char* name;
    float widthMM;  // long edge of the frame
};
extern const FilmFormat kFilmFormats[];
extern const int kFilmFormatCount;

// Renders the scene into an HDR buffer, then "shoots" it on film:
// exposure -> halation -> grain -> spektrafilm negative/print LUT -> screen.
class FilmPass {
public:
    ~FilmPass();

    bool init(const std::string& assetDir);
    bool reloadShaders();

    void beginScene(int width, int height);  // bind the HDR target and clear it
    void endScene();                         // resolve MSAA
    // mode 0 = film, 1 = plain ACES tone map, 2 = pass through (debug views)
    void present(const FilmSettings& s, int mode, int frameIndex);

    int stockCount() const { return int(m_stocks.size()); }
    const char* stockLabel(int i) const { return m_stocks[i].label.c_str(); }
    int findStock(const std::string& slug) const;

private:
    struct Stock {
        std::string slug, label;
        GLuint lut = 0;     // 3D texture, ACEScct -> sRGB
        GLuint curve = 0;   // 256 x 1, density of R/G/B layers vs log10 exposure
        float logMin = -3.0f, logMax = 4.0f;
        glm::vec3 dmax{2.0f};
    };

    bool loadStock(const std::string& dir, Stock& st);
    void createTargets(int w, int h);
    void releaseTargets();
    void blur(GLuint src, GLuint dstFbo, GLuint tmpFbo, GLuint tmpTex, float sigmaPx);

    std::vector<Stock> m_stocks;
    Shader m_blur, m_final;
    GLuint m_vao = 0;
    GLuint m_noise = 0;
    float m_noiseBlurGain = 1.0f;

    int m_w = 0, m_h = 0;
    GLuint m_msFbo = 0, m_msColor = 0, m_msDepth = 0;
    GLuint m_sceneFbo = 0, m_sceneTex = 0;
    GLuint m_tmpFbo = 0, m_tmpTex = 0;
    GLuint m_haloFbo[3] = {}, m_haloTex[3] = {};
    int m_sceneMips = 1;
};
