/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "SmoothCornerClip.h"

#include <SkData.h>
#include <SkString.h>
#include <utils/Log.h>

namespace android {
namespace renderengine {
namespace skia {

namespace {

// Signed-distance coverage for a rounded rectangle, evaluated per pixel. This is the form of
// HyperOS's makeCommonCornerShader mask: 1 well inside the shape, 0 outside, with a one-pixel
// anti-aliased ramp on the boundary. HyperOS composites a 512x512 mask texture and interpolates
// between corners (ltInterpParams/rtInterpParams/...); evaluating the distance directly gives the
// same coverage without the texture or the per-corner interpolation uniforms.
constexpr char kSmoothCornerSkSL[] = R"(
    uniform float4 rect;       // left, top, right, bottom
    uniform float4 radii;      // topLeft, topRight, bottomRight, bottomLeft
    uniform float2 resolution; // canvas size, for the one-pixel anti-alias ramp

    float sdRoundRect(float2 p, float2 halfSize, float4 r) {
        // r in order: topLeft, topRight, bottomRight, bottomLeft
        float rTop = mix(r.x, r.y, step(0.0, p.x));
        float rBot = mix(r.w, r.z, step(0.0, p.x));
        float radius = mix(rTop, rBot, step(0.0, p.y));
        float2 q = abs(p) - halfSize + radius;
        return min(max(q.x, q.y), 0.0) + length(max(q, float2(0.0))) - radius;
    }

    half4 main(float2 fragCoord) {
        float2 centre = float2((rect.x + rect.z) * 0.5, (rect.y + rect.w) * 0.5);
        float2 halfSize = float2((rect.z - rect.x) * 0.5, (rect.w - rect.y) * 0.5);
        float d = sdRoundRect(fragCoord - centre, halfSize, radii);
        // One device pixel of anti-aliasing, matching the smoothstep in HyperOS's mask shader.
        float aa = max(1.0, resolution.y / max(rect.w - rect.y, 1.0));
        float coverage = 1.0 - smoothstep(-aa, 0.0, d);
        return half4(coverage, coverage, coverage, coverage);
    }
)";

}  // namespace

bool SmoothCornerClip::clip(SkCanvas* canvas, const SkRect& bounds, const SkVector radii[4]) {
    if (canvas == nullptr || bounds.isEmpty()) {
        return false;
    }
    if (radii[0].fX <= 0.f && radii[1].fX <= 0.f && radii[2].fX <= 0.f && radii[3].fX <= 0.f) {
        return false;
    }
    if (!mEffect && !mEffectFailed) {
        SkRuntimeEffect::Options options;
        options.fName = "EdithSmoothCornerClip";
        auto [effect, error] = SkRuntimeEffect::MakeForShader(SkString(kSmoothCornerSkSL), options);
        if (!effect) {
            ALOGE("SmoothCornerClip: effect build failed: %s", error.c_str());
            mEffectFailed = true;
            return false;
        }
        mEffect = std::move(effect);
    }
    if (!mEffect) {
        return false;
    }

    struct Uniforms {
        float rect[4];
        float radii[4];
        float resolution[2];
    } uniforms = {
            {bounds.left(), bounds.top(), bounds.right(), bounds.bottom()},
            {radii[0].fX, radii[1].fX, radii[2].fX, radii[3].fX},
            {static_cast<float>(canvas->getBaseLayerSize().fWidth),
             static_cast<float>(canvas->getBaseLayerSize().fHeight)},
    };

    sk_sp<SkData> data = SkData::MakeWithCopy(&uniforms, sizeof(uniforms));
    if (!data) {
        return false;
    }
    sk_sp<SkShader> shader = mEffect->makeShader(std::move(data), /*uniforms=*/{},
                                                /*children=*/{}, /*localMatrix=*/nullptr);
    if (!shader) {
        ALOGE("SmoothCornerClip: makeShader failed");
        return false;
    }
    canvas->clipShader(std::move(shader));
    return true;
}

}  // namespace skia
}  // namespace renderengine
}  // namespace android
