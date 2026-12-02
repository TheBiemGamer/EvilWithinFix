#include "ewf.h"

#include <cmath>

namespace ewf {

std::atomic<long> g_shakeFrames, g_bobFrames;

namespace {

// Never freed: unhooking at DLL detach would run after safetyhook's own statics are gone.
SafetyHookMid& g_shakeHook = *new SafetyHookMid;
SafetyHookMid& g_bobHook = *new SafetyHookMid;
SafetyHookMid& g_fovHook = *new SafetyHookMid;

// Some frames apply the shake without rewriting it, so remember the game's values
// and rescale those instead of compounding the scale on our own output.
void ScaleSceneShake(uint8_t* view) {
    static const uint32_t offs[6] = {0x2fc, 0x300, 0x304, 0x35c, 0x360, 0x364};
    static float orig[6], written[6];
    for (int i = 0; i < 6; i++) {
        float* f = (float*)(view + offs[i]);
        if (*f != written[i] || *f == 0.0f) orig[i] = *f;
        *f = written[i] = orig[i] * cfg.sceneShake;
    }
    g_shakeFrames++;
}

// Scale the tangent rather than the angle, so zoomed-in aiming views stay proportional.
float ScaleFov(float deg) {
    float scale = cfg.fovScale;
    if (scale == 1.0f || deg <= 0.0f || deg >= 179.0f) return deg;
    const float k = 3.14159265f / 360.0f;
    float out = atanf(tanf(deg * k) * scale) / k;
    return out < 179.0f ? out : 179.0f;
}

void ShakeView(SafetyHookContext& c) { ScaleSceneShake((uint8_t*)c.rdi); }

void ScaleCameraSway(SafetyHookContext& c) {
    c.xmm6.f32[0] *= cfg.cameraSway;
    g_bobFrames++;
}

void ScaleViewFov(SafetyHookContext& c) {
    c.xmm1.f32[0] = ScaleFov(c.xmm1.f32[0]);
    c.xmm2.f32[0] = ScaleFov(c.xmm2.f32[0]);
}

}  // namespace

// idView::ApplyHandheldShake adds the shake translation (+0x2fc) and angles (+0x35c)
// to the render view (rdi).
bool HookSceneShake(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00 "
        "48 81 C3 98 00 00 00 48 8D 54 24 20 48 8B CB 66 0F 5A C0 66 0F 5A C9 66 0F 5A D2 "
        "F3 0F 58 87 FC 02 00 00");
    return InstallMid(g_shakeHook, "scene shake", m, 0, ShakeView);
}

// idView::ApplyBob adds viewBob/viewBobAngles by the weight in xmm6 but sets roll to (1 - weight) *
// view roll + weight * bob roll; scaling before (1 - weight) is taken tilts the look-back camera.
bool HookCameraSway(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "48 8D BE 98 00 00 00 48 8D 54 24 20 48 8B CF 0F 28 F0 E8 ?? ?? ?? ?? "
        "F3 0F 10 1D ?? ?? ?? ?? 0F 57 D2 0F 28 CB F3 0F 5C CE "
        "0F 2F D1 77 0D 0F 2F CB 76 05 0F 28 D3 EB 03 0F 28 D1 F3 0F 10 64 24 28");
    // At +59, after (1 - weight) is clamped into xmm2.
    return InstallMid(g_bobHook, "camera sway", m, 59, ScaleCameraSway);
}

// idRenderWorldLocal::RenderScene loads the view's fov_x and fov_y into xmm1 and xmm2 to
// build the projection; scaling the registers leaves the view itself untouched.
bool HookFov(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "F3 0F 10 87 78 02 00 00 F3 0F 10 9F 74 02 00 00 F3 0F 10 97 70 02 00 00 49 8B CC "
        "F3 0F 10 8F 6C 02 00 00 F3 44 0F 11 44 24 30 F3 0F 11 74 24 28 F3 0F 11 44 24 20");
    // At +35, after the last of the four loads.
    return InstallMid(g_fovHook, "fov", m, 35, ScaleViewFov);
}

}  // namespace ewf
