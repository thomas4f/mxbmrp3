// ============================================================================
// wasm/render.cpp
// One browser frame, on the plugin's side of the module: the real Draw export,
// then the frame the Direct GL renderer would be handed (HudManager::buildGlFrame)
// drawn by the plugin's own software renderer - the one the companion window
// falls back to. A separate TU from wasm/host.cpp because the harness's
// plugin_api.h and the plugin's headers both define the game's structs.
// ============================================================================
#include "core/hud_manager.h"
#include "core/hud_sw_renderer.h"

extern "C" void Draw(int, int*, void**, int*, void**);

namespace {
hudsw::Renderer s_renderer;
hudsw::Image s_img;
}  // namespace

// RGBA, w*h*4 bytes, valid until the next call.
extern "C" const uint8_t* wasmRenderFrame(int state, int w, int h) {
    if (s_img.w != w || s_img.h != h) s_img.resize(w, h);
    int nq = 0, ns = 0;
    void* q = nullptr;
    void* s = nullptr;
    Draw(state, &nq, &q, &ns, &s);
    HudManager& hm = HudManager::getInstance();
    const hudsw::Frame f = hm.buildGlFrame(static_cast<const SPluginQuad_t*>(q), nq,
                                           static_cast<const SPluginString_t*>(s), ns,
                                           hm.gameFrameLayers());
    s_renderer.render(s_img, f, 0, 0, 0, 0);
    return s_img.px.data();
}
