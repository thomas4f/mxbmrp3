// ============================================================================
// wasm/render_webgl.cpp
// The browser build's GPU path: the frame Direct GL is handed
// (HudManager::buildGlFrame), batched by the SAME core/render_batch.h that the
// Direct GL and D3D11 backends use, and drawn with WebGL2 on the page's canvas.
// Only the API calls are new here; geometry, UVs, sprite/font resolution, text
// layout and run coalescing all come from the shared batcher, so this backend
// agrees with the other two by construction.
//
// WHY WebGL2 AND NOT THE DIRECT GL BACKEND ITSELF. Direct GL is GL 1.1
// fixed-function by design (its header says why) and joins the GAME's context,
// saving and restoring the game's state around every draw. WebGL has no fixed
// function, and Emscripten's GL 1.x emulation is incomplete; the state it saves
// (Push/PopAttrib, PolygonMode) is what is missing. The D3D11 backend is the
// closer model - its own context, two small shaders, a dynamic vertex buffer -
// and this file follows it line for line: the same sampler (linear, mips,
// clamp), the same blend (straight-alpha src-over, alpha accumulates
// coverage), the same 4x MSAA, the same two pixel programs:
//   sprite: texel x vertex colour            (psSprite)
//   text:   (colour.rgb, coverage x colour.a) (psText; R8 here, A8 there)
//
// WHAT IT CANNOT SHOW: the game's own look (faded edges). That comes from the
// game's engine drawing its primitives; like Direct GL, this draws ours, so
// edges are cut.
//
// The software renderer stays the path where WebGL2 is missing (node, which
// runs the smoke test and shoot.mjs, and any browser that refuses a context):
// one canvas cannot take both a WebGL and a 2D context, so the choice is made
// once, at startup, and a lost context is waited out rather than swapped.
// ============================================================================
#include <emscripten.h>
#include <emscripten/html5.h>
#include <GLES3/gl3.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "core/hud_manager.h"
#include "core/hud_sw_renderer.h"
#include "core/render_asset_decode.h"
#include "core/render_batch.h"
#include "core/ui_viewport.h"

extern "C" void Draw(int, int*, void**, int*, void**);

namespace {

const char* kVs = R"(#version 300 es
layout(location = 0) in vec2 pos;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 col;
out vec2 vUv;
out vec4 vCol;
void main() { gl_Position = vec4(pos, 0.0, 1.0); vUv = uv; vCol = col; })";

const char* kPsSprite = R"(#version 300 es
precision mediump float;
in vec2 vUv;
in vec4 vCol;
uniform sampler2D tex;
out vec4 o;
void main() { o = texture(tex, vUv) * vCol; })";

const char* kPsText = R"(#version 300 es
precision mediump float;
in vec2 vUv;
in vec4 vCol;
uniform sampler2D tex;
out vec4 o;
void main() { o = vec4(vCol.rgb, texture(tex, vUv).r * vCol.a); })";

struct Gl {
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = 0;
    bool lost = false;
    GLuint progSprite = 0, progText = 0, vao = 0, vbo = 0, white = 0;
    size_t vbCapacity = 0;
    // Per name, as the D3D backend keeps them; 0 = decode failed (asked once).
    std::map<std::string, GLuint> texs, fonts;
    std::map<std::string, hudassets::FntFont> fontMetrics;
    hudbatch::TextureCache texCache;
    std::vector<hudbatch::Vertex> verts;
    std::vector<hudbatch::Run> runs;
} g;

// A GL name as the batcher's opaque handle. Names start at 1, so 0 (a failed
// decode) is the batcher's "skip this primitive".
const void* handle(GLuint name) { return reinterpret_cast<const void*>(static_cast<uintptr_t>(name)); }
GLuint name(const void* h) { return static_cast<GLuint>(reinterpret_cast<uintptr_t>(h)); }

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {};
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::printf("[wasm] WebGL2 shader did not compile: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint link(const char* ps) {
    GLuint vs = compile(GL_VERTEX_SHADER, kVs), fs = compile(GL_FRAGMENT_SHADER, ps);
    if (!vs || !fs) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(p); return 0; }
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "tex"), 0);
    return p;
}

// The sampler the D3D backend sets once (MIN_MAG_MIP_LINEAR, clamp), per
// texture here; a chain of one level samples LINEAR without mips.
void sampler(bool mips) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

GLuint upload(const std::vector<hudassets::MipLevel>& mips, const uint8_t* base, int w, int h,
              bool rgba) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const GLenum ifmt = rgba ? GL_RGBA8 : GL_R8, fmt = rgba ? GL_RGBA : GL_RED;
    if (mips.empty()) {
        glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, base);
    } else {
        for (size_t i = 0; i < mips.size(); ++i)
            glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), ifmt, mips[i].w, mips[i].h, 0, fmt,
                         GL_UNSIGNED_BYTE, mips[i].px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mips.size() - 1));
    }
    sampler(!mips.empty());
    return t;
}

struct WebGlResolver : hudbatch::Resolver {
    const void* texture(const std::string& base, bool icon, const std::string& root) override {
        auto it = g.texs.find(base);
        if (it != g.texs.end()) return handle(it->second);
        hudassets::Texture t = hudassets::decodeTga(hudsw::readFile(hudassets::spritePath(root, base, icon)));
        GLuint n = 0;
        if (t.ok) {
            if (icon) hudassets::buildTexMips(t);   // icons only, as the D3D backend (see there)
            n = upload(t.mips, t.rgba.data(), t.w, t.h, true);
        }
        g.texs[base] = n;
        return handle(n);
    }
    const void* font(const std::string& base, const std::string& root,
                     const hudassets::FntFont** outFont) override {
        auto it = g.fonts.find(base);
        if (it == g.fonts.end()) {
            hudassets::FntFont f = hudassets::decodeFnt(hudsw::readFile(hudassets::fntPath(root, base)));
            GLuint n = 0;
            if (f.ok) n = upload(f.mips, f.atlas.data(), f.aw, f.ah, false);
            f.releasePixels();   // the GPU has them now; see FntFont::releasePixels
            g.fontMetrics[base] = std::move(f);
            it = g.fonts.emplace(base, n).first;
        }
        if (!it->second) return nullptr;
        *outFont = &g.fontMetrics[base];
        return handle(it->second);
    }
    const void* white() override { return handle(g.white); }
};

// Everything that lives in the context; again after a restored context.
bool createObjects() {
    g.progSprite = link(kPsSprite);
    g.progText = link(kPsText);
    if (!g.progSprite || !g.progText) return false;
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    g.vbCapacity = 0;
    static_assert(sizeof(hudbatch::Vertex) == 20, "POS float2, UV float2, COL rgba8");
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(hudbatch::Vertex), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(hudbatch::Vertex), reinterpret_cast<void*>(8));
    glEnableVertexAttribArray(2);   // the game's ABGR little-endian = bytes R,G,B,A
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(hudbatch::Vertex), reinterpret_cast<void*>(16));
    const uint8_t px[4] = { 255, 255, 255, 255 };
    g.white = upload({}, px, 1, 1, true);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    return true;
}

// A context lost and given back has none of its objects: forget every name,
// and the batcher's slots that point at them, then make them again.
EM_BOOL onLost(int, const void*, void*) { g.lost = true; return EM_TRUE; }
EM_BOOL onRestored(int, const void*, void*) {
    g.texs.clear();
    g.fonts.clear();
    g.fontMetrics.clear();
    g.texCache.invalidate();
    g.lost = !createObjects();
    return EM_TRUE;
}

void drawBatch() {
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (g.verts.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    const size_t bytes = g.verts.size() * sizeof(hudbatch::Vertex);
    if (g.verts.size() > g.vbCapacity) {   // grow, as the D3D backend does
        g.vbCapacity = g.verts.size() + g.verts.size() / 2;
        glBufferData(GL_ARRAY_BUFFER, g.vbCapacity * sizeof(hudbatch::Vertex), nullptr, GL_DYNAMIC_DRAW);
    }
    glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, g.verts.data());
    glActiveTexture(GL_TEXTURE0);
    GLuint bound = 0;
    for (const hudbatch::Run& r : g.runs) {
        if (!r.count) continue;
        const GLuint p = r.shader == hudbatch::Shader::Text ? g.progText : g.progSprite;
        if (p != bound) { glUseProgram(p); bound = p; }
        glBindTexture(GL_TEXTURE_2D, name(r.tex));
        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(r.start), static_cast<GLsizei>(r.count));
    }
}

// The frame the software path would draw, built once for whichever draws it.
hudsw::Frame drawPlugin(int state) {
    int nq = 0, ns = 0;
    void* q = nullptr;
    void* s = nullptr;
    Draw(state, &nq, &q, &ns, &s);
    HudManager& hm = HudManager::getInstance();
    return hm.buildGlFrame(static_cast<const SPluginQuad_t*>(q), nq,
                           static_cast<const SPluginString_t*>(s), ns, hm.gameFrameLayers());
}

void renderGl(const hudsw::Frame& f, int w, int h) {
    const UiViewport::Rect vp = UiViewport::compute(w, h);
    WebGlResolver res;
    hudbatch::build(f, w, h, static_cast<float>(vp.x), static_cast<float>(vp.y),
                    static_cast<float>(vp.w), static_cast<float>(vp.h), res, g.verts, g.runs,
                    &g.texCache);
    glViewport(0, 0, w, h);
    drawBatch();
}

}  // namespace

// Make the canvas's WebGL2 context. False = no WebGL2 here (node, or a browser
// that refuses one): the caller keeps the software path, and the canvas has no
// context yet, so the 2D one it needs is still free to take.
extern "C" bool wasmWebGlStart(int w, int h) {
    emscripten_set_canvas_element_size("#canvas", w, h);
    EmscriptenWebGLContextAttributes a;
    emscripten_webgl_init_context_attributes(&a);
    a.majorVersion = 2;
    a.minorVersion = 0;
    a.alpha = EM_TRUE;                // the page's backdrop shows through, as with the 2D path
    a.premultipliedAlpha = EM_TRUE;   // src-over onto a clear of 0 leaves premultiplied RGBA
    a.antialias = EM_TRUE;            // the D3D backend's 4x MSAA
    a.depth = EM_FALSE;
    a.stencil = EM_FALSE;
    a.preserveDrawingBuffer = EM_FALSE;
    g.ctx = emscripten_webgl_create_context("#canvas", &a);
    if (g.ctx <= 0) return false;
    emscripten_webgl_make_context_current(g.ctx);
    if (!createObjects()) {
        emscripten_webgl_destroy_context(g.ctx);
        g.ctx = 0;
        return false;
    }
    emscripten_set_webglcontextlost_callback("#canvas", nullptr, EM_FALSE, onLost);
    emscripten_set_webglcontextrestored_callback("#canvas", nullptr, EM_FALSE, onRestored);
    GLint samples = 0;
    glGetIntegerv(GL_SAMPLES, &samples);
    std::printf("[wasm] drawing with WebGL2 (%dx MSAA): %s\n", samples,
                reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    std::printf("Drawing with WebGL2\n");
    return true;
}

// One browser frame on the GPU. While the context is lost the plugin still
// runs (its clocks and state move on); only the drawing waits.
extern "C" void wasmWebGlFrame(int state, int w, int h) {
    const hudsw::Frame f = drawPlugin(state);
    if (g.lost) return;
    renderGl(f, w, h);
}

// The page's check that both paths draw the same picture (wasm/page.mjs): ONE
// plugin frame, drawn by the software renderer and by WebGL2, compared pixel by
// pixel in the premultiplied form both produce over a clear of 0. Returns the
// pixels whose channels differ by more than `tol`, out of w*h.
extern "C" EMSCRIPTEN_KEEPALIVE int wasm_compare_renderers(int w, int h, int tol) {
    if (!g.ctx || g.lost) return -1;
    const hudsw::Frame f = drawPlugin(0);
    hudsw::Image sw;
    sw.resize(w, h);
    hudsw::Renderer swr;
    swr.render(sw, f, 0, 0, 0, 0);
    renderGl(f, w, h);
    std::vector<uint8_t> gl(static_cast<size_t>(w) * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, gl.data());
    int differ = 0;
    for (int y = 0; y < h; ++y) {
        const uint8_t* a = &sw.px[static_cast<size_t>(y) * w * 4];
        const uint8_t* b = &gl[static_cast<size_t>(h - 1 - y) * w * 4];   // GL reads bottom-up
        for (int x = 0; x < w * 4; x += 4) {
            for (int c = 0; c < 4; ++c) {
                const int d = static_cast<int>(a[x + c]) - static_cast<int>(b[x + c]);
                if (d > tol || -d > tol) { ++differ; break; }
            }
        }
    }
    return differ;
}
