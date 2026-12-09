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

#pragma once

#include <optional>

#include <SkCanvas.h>
#include <SkRRect.h>
#include <SkRefCnt.h>
#include <SkRuntimeEffect.h>

#include <android/gui/BorderSettings.h>
#include <android/gui/CornerTipSettings.h>

namespace android {
namespace renderengine {
namespace skia {

/**
 * HyperOS's smooth-corner clip.
 *
 * <p>HyperOS rounds a floating window by clipping the render pass rather than by setting a layer
 * radius: {@code MiRenderEngine::clipSmoothCorner} builds a SkSL runtime effect
 * ({@code makeCommonCornerShader}) and applies it with {@code SkCanvas::clipShader}. A layer
 * radius cannot do this job, because the pixels that draw belong to the client's own
 * {@code VRI-*} surface while the radius is a property of the window-manager container above it;
 * a canvas clip applies to everything drawn after it, which is the whole subtree.
 *
 * <p>The SkSL below is derived from the {@code makeCommonCornerShader} program recovered from the
 * shipped HyperOS SurfaceFlinger. That program composites an anti-aliased rounded-rectangle mask
 * from four per-corner radii; the simplified form here evaluates the same signed-distance field
 * directly, which produces the same coverage without HyperOS's 512x512 mask texture and its
 * per-corner interpolation uniforms.
 *
 * <p>Coverage is 1 inside the rounded rectangle and falls to 0 across a one-pixel band at the
 * edge, which is what the canvas clip multiplies into the drawn content.
 */
class SmoothCornerClip {
public:
    SmoothCornerClip() = default;

    /**
     * Clips {@code canvas} to a rounded rectangle of {@code radii} about {@code bounds}.
     *
     * <p>Returns false, leaving the canvas untouched, when the radii are empty or the effect could
     * not be built; the caller then draws unclipped exactly as it would without HyperOS's clip.
     */
    bool clip(SkCanvas* canvas, const SkRect& bounds, const SkVector radii[4]);

    /** Convenience for a single uniform radius. */
    bool clip(SkCanvas* canvas, const SkRect& bounds, float radius) {
        const SkVector r = {radius, radius};
        const SkVector radii[4] = {r, r, r, r};
        return clip(canvas, bounds, radii);
    }

private:
    sk_sp<SkRuntimeEffect> mEffect;
    bool mEffectFailed = false;
};

}  // namespace skia
}  // namespace renderengine
}  // namespace android
