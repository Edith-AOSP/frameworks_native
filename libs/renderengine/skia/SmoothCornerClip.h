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

#include <SkCanvas.h>
#include <SkColor.h>
#include <SkImage.h>
#include <SkRRect.h>
#include <SkRefCnt.h>
#include <SkRuntimeEffect.h>

namespace android {
namespace renderengine {
namespace skia {

/**
 * HyperOS's corner coverage masks.
 *
 * <p>Ports {@code MiRenderEngine::makeCommonCornerShader} and
 * {@code makeCommonCornerStrokeShader} against the shipped 512x512 alpha masks. The clip and the
 * stroke sample one outline.
 */
class SmoothCornerClip {
public:
    SmoothCornerClip() = default;

    /**
     * Clips {@code canvas} to {@code rrect} through the corner mask.
     *
     * <p>Returns false when a plain rounded-rect clip is the correct fallback.
     */
    bool clip(SkCanvas* canvas, const SkRRect& rrect);

    /**
     * Strokes the outline of {@code rrect} through the stroke mask.
     *
     * <p>Returns false when the stroke mask cannot be built or the corners are not circular.
     */
    bool drawBorder(SkCanvas* canvas, const SkRRect& rrect, float strokeWidth,
                    const SkColor4f& color);

private:
    sk_sp<SkShader> makeCornerShader(const SkRRect& rrect, sk_sp<SkShader> image);
    sk_sp<SkShader> makeCornerStrokeShader(const SkRRect& rrect, float strokeWidth,
                                           sk_sp<SkShader> image);
    bool ensureEffects();
    bool ensureMasks();

    sk_sp<SkRuntimeEffect> mCornerEffect;
    sk_sp<SkRuntimeEffect> mStrokeEffect;
    sk_sp<SkImage> mMaskNormal;
    sk_sp<SkImage> mMaskInterp;
    bool mCornerEffectFailed = false;
    bool mStrokeEffectFailed = false;
    bool mMasksFailed = false;
};

}  // namespace skia
}  // namespace renderengine
}  // namespace android
