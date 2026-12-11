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

#include <SkBitmap.h>
#include <SkData.h>
#include <SkM44.h>
#include <SkShader.h>
#include <SkString.h>
#include <utils/Log.h>

#include <algorithm>
#include <cmath>

namespace android {
namespace renderengine {
namespace skia {

namespace {

constexpr int kMaskSize = 512;
constexpr float kRadiusScale = 1.52866f;
constexpr float kRadiusOffsetScale = 0.52866006f;
constexpr float kInterpStart = 0.6541676771946132f;
constexpr float kInterpWidth = 2.048f;

constexpr char kCornerSkSL[] = R"(
        uniform shader maskShader;
        uniform shader image;
        uniform vec2 cropCenter;
        uniform vec4 leftRect;
        uniform vec4 rectAndOrigin;
        uniform vec4 cornerTop;
        uniform vec4 cornerBottom;
        uniform vec4 ltInterpParams;
        uniform vec4 rtInterpParams;
        uniform vec4 lbInterpParams;
        uniform vec4 rbInterpParams;
        uniform float useInterpCorner;
        uniform int sameCorner;

        vec4 mixMaskColor(vec2 radius, vec2 xy, vec4 params, vec4 color) {
            vec2 uv = 512.0 * mix(vec2(useInterpCorner * (1 - params[0])), vec2(1.0), (xy / radius)) + params[1];
            float maskAlpha = maskShader.eval(uv).a;
            maskAlpha = useInterpCorner * clamp((maskAlpha - params[2]) / (params[3] - params[2]), 0.0, 1.0)
                        + (1.0 - useInterpCorner) * maskAlpha;
            color *= maskAlpha;
            return color;
        }

        half4 main(vec2 xy) {
            vec4 color = image.eval(xy);
            if (sameCorner == 1) {
                vec2 position = abs(xy - cropCenter);
                if (any(lessThan(position, leftRect.zw))) {
                    return color;
                }
                return mixMaskColor(cornerTop.xy, leftRect.xy - position, ltInterpParams, color);
            } else {
                xy -= rectAndOrigin.zw;
                if (all(lessThan(xy, cornerTop.xy))) {
                    return mixMaskColor(cornerTop.xy, xy, ltInterpParams, color);
                }
                xy.x = rectAndOrigin.x - xy.x;
                if (all(lessThan(xy, cornerTop.zw))) {
                    return mixMaskColor(cornerTop.zw, xy, rtInterpParams, color);
                }
                xy.y = rectAndOrigin.y - xy.y;
                if (all(lessThan(xy, cornerBottom.xy))) {
                    return mixMaskColor(cornerBottom.xy, xy, rbInterpParams, color);
                }
                xy.x = rectAndOrigin.x - xy.x;
                if (all(lessThan(xy, cornerBottom.zw))) {
                    return mixMaskColor(cornerBottom.zw, xy, lbInterpParams, color);
                }
            }
            return color;
        }
)";

constexpr char kCornerStrokeSkSL[] = R"(
        uniform shader maskShader;
        uniform shader image;
        uniform vec2 cropCenter;
        uniform vec4 leftRect;
        uniform vec2 clearRects[4];
        uniform float useInterpCorner;
        uniform int sameCorner;
        uniform vec4 rectAndOrigin;
        uniform float strokeWidth;
        uniform float radiusOffset;
        uniform vec4 corner;
        uniform vec4 ltInterpParams;
        uniform vec4 rtInterpParams;
        uniform vec4 lbInterpParams;
        uniform vec4 rbInterpParams;

        vec4 mixMaskColor(float radius, vec2 xy, vec4 params, vec4 color, float radiusOffset) {
            vec2 uv =  params[1] + 512.0 * mix((xy / (radius + radiusOffset)),
                ((clamp((xy / (radius + radiusOffset * params[1])), 0.0, 1.0) - 1.0) * params[0] + 1.0), useInterpCorner);
            float maskAlpha = maskShader.eval(uv).a;
            maskAlpha = mix(maskAlpha, clamp((maskAlpha - params[2]) / (params[3] - params[2]), 0.0, 1.0), useInterpCorner);
            return color * maskAlpha;
        }

        vec4 drawCornerStroke(vec2 xy, float outLeftRectParams, vec4 interpParams,vec4 color) {
            if (outLeftRectParams == strokeWidth * 0.5) {
                return color;
            }
            vec4 outMask = mixMaskColor(outLeftRectParams, xy, interpParams, color, radiusOffset);
            float inMaskAlpha = mixMaskColor(outLeftRectParams - strokeWidth, xy - strokeWidth,
                                             interpParams, color, -radiusOffset).a;
            if (any(lessThan(xy, vec2(strokeWidth)))) {
                return outMask;
            }
            else {
                return (1.0 - inMaskAlpha) * outMask;
            }
        }

        bool inOffsetRect(vec2 xy, vec2 anchor, vec2 offset) {
            vec2 minP = anchor - offset;
            vec2 maxP = anchor;

            vec2 finalMin = min(minP, maxP);
            vec2 finalMax = max(minP, maxP);

            return all(greaterThanEqual(xy, finalMin)) &&
                       all(lessThanEqual(xy, finalMax));
        }

        half4 main(vec2 xy) {
            vec4 color = image.eval(xy);
            if (sameCorner == 1) {
                vec2 position_xy = abs(xy - cropCenter);
                if(all(lessThan(position_xy, leftRect.zw))) {
                    return vec4(0.0);
                }

                return drawCornerStroke(leftRect.xy - position_xy, corner[0], ltInterpParams, color);
            } else {
                // first clear inner rect
                for (int i = 0; i < 4; ++i) {
                    if (inOffsetRect(xy, cropCenter, clearRects[i])) {
                        return vec4(0.0);
                    }
                }

                xy -= rectAndOrigin.zw;
                vec2 xy1 = xy;

                if (all(lessThan(xy, corner.xx))) {
                    return drawCornerStroke(xy, corner[0], ltInterpParams, color);
                }

                xy.x = rectAndOrigin.x - xy.x;
                if (all(lessThan(xy, corner.yy))) {
                    return drawCornerStroke(xy, corner[1], rtInterpParams, color);
                }

                xy.y = rectAndOrigin.y - xy.y;
                if (all(lessThan(xy, corner.zz))) {
                    return drawCornerStroke(xy, corner[2], rbInterpParams, color);
                }

                xy.x = rectAndOrigin.x - xy.x;
                if (all(lessThan(xy, corner.ww))) {
                    return drawCornerStroke(xy, corner[3], lbInterpParams, color);
                }

                vec2 area = abs(xy1 - rectAndOrigin.xy * 0.5) - rectAndOrigin.xy * 0.5 + strokeWidth;
                if (any(greaterThan(area, vec2(0.0)))) {
                    return color;
                }
                return vec4(0.0);
            }
            return color;
        }
)";

SkVector cornerRadius(const SkRRect& rrect, int corner) {
    switch (corner) {
        case 0:
            return rrect.radii(SkRRect::kUpperLeft_Corner);
        case 1:
            return rrect.radii(SkRRect::kUpperRight_Corner);
        case 2:
            return rrect.radii(SkRRect::kLowerRight_Corner);
        default:
            return rrect.radii(SkRRect::kLowerLeft_Corner);
    }
}

float cornerInterp(const SkRRect& rrect, int corner) {
    const double minDim = std::min(rrect.width(), rrect.height());
    const double start = minDim * 0.5 * kInterpStart;
    const double span = minDim * 0.5 - start;
    if (span <= 0.0) {
        return 0.f;
    }
    const double t = (cornerRadius(rrect, corner).fX - start) / span;
    return static_cast<float>(std::clamp(t, 0.0, 1.0));
}

// MiRenderEngine::setInterpMask: scales one corner's radii and writes its interpolation uniform.
SkV2 setInterpMask(const SkRRect& rrect, SkRuntimeEffectBuilder& builder, int corner) {
    static const char* const kNames[4] = {
            "ltInterpParams",
            "rtInterpParams",
            "rbInterpParams",
            "lbInterpParams",
    };
    const float t = cornerInterp(rrect, corner);
    const SkVector radius = cornerRadius(rrect, corner);
    const float scale = (1.f - t) * kRadiusOffsetScale + 1.f;
    const SkV2 scaled = {radius.fX * scale, radius.fY * scale};

    int pow2 = 1;
    const int maxRadius = static_cast<int>(std::max(scaled.x, scaled.y));
    while (pow2 < maxRadius) {
        pow2 <<= 1;
    }
    float band = static_cast<float>(kInterpWidth / pow2 * 4.0 * 1.5);
    band = std::clamp(band, 0.f, 1.f);
    const float lower = std::clamp(t - band * 0.5f, 0.f, 1.f);
    const float upper = std::clamp(t + band * 0.5f, 0.f, 1.f);

    builder.uniform(kNames[corner]) = SkV4{1.f - 0.1f * t, 1.f - t, lower, upper};
    return scaled;
}

sk_sp<SkShader> maskShaderFor(const sk_sp<SkImage>& image) {
    if (!image) {
        return nullptr;
    }
    // MiRenderEngine samples the mask with SkFilterMode::kLinear and SkMipmapMode::kLinear.
    return image->makeRawShader(
            SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr);
}

}  // namespace

bool SmoothCornerClip::ensureEffects() {
    if (!mCornerEffect && !mCornerEffectFailed) {
        SkRuntimeEffect::Options options;
        options.fName = "EdithSmoothCorner";
        auto [effect, error] = SkRuntimeEffect::MakeForShader(SkString(kCornerSkSL), options);
        if (!effect) {
            ALOGE("SmoothCornerClip: corner effect build failed: %s", error.c_str());
            mCornerEffectFailed = true;
        } else {
            mCornerEffect = std::move(effect);
        }
    }
    if (!mStrokeEffect && !mStrokeEffectFailed) {
        SkRuntimeEffect::Options options;
        options.fName = "EdithSmoothCornerStroke";
        auto [effect, error] = SkRuntimeEffect::MakeForShader(SkString(kCornerStrokeSkSL), options);
        if (!effect) {
            ALOGE("SmoothCornerClip: stroke effect build failed: %s", error.c_str());
            mStrokeEffectFailed = true;
        } else {
            mStrokeEffect = std::move(effect);
        }
    }
    return mCornerEffect && mStrokeEffect;
}

bool SmoothCornerClip::ensureMasks() {
    if (mMaskNormal && mMaskInterp) {
        return true;
    }
    if (mMasksFailed) {
        return false;
    }

    const SkImageInfo info = SkImageInfo::Make(kMaskSize, kMaskSize, kAlpha_8_SkColorType,
                                               kUnpremul_SkAlphaType);
    constexpr size_t kBaseLevelBytes = static_cast<size_t>(kMaskSize) * kMaskSize;
    auto load = [&info](const char* path) -> sk_sp<SkImage> {
        sk_sp<SkData> data = SkData::MakeFromFileName(path);
        if (!data || data->size() < kBaseLevelBytes) {
            ALOGE("SmoothCornerClip: cannot load %s", path);
            return nullptr;
        }
        SkBitmap bitmap;
        if (!bitmap.tryAllocPixels(info)) {
            return nullptr;
        }
        memcpy(bitmap.getPixels(), data->bytes(), kBaseLevelBytes);
        sk_sp<SkImage> image = SkImages::RasterFromBitmap(bitmap);
        return image ? image->withDefaultMipmaps() : nullptr;
    };

    mMaskNormal = load("/product/etc/data_741236.bin");
    mMaskInterp = load("/product/etc/data_741237.bin");
    if (!mMaskNormal || !mMaskInterp) {
        ALOGE("SmoothCornerClip: corner masks unavailable");
        mMasksFailed = true;
        return false;
    }
    return true;
}

sk_sp<SkShader> SmoothCornerClip::makeCornerShader(const SkRRect& rrect, sk_sp<SkShader> image) {
    if (!ensureEffects() || !ensureMasks()) {
        return nullptr;
    }

    SkRuntimeEffectBuilder builder(mCornerEffect);
    const SkRect& bounds = rrect.rect();
    const float width = rrect.width();
    const float height = rrect.height();
    const bool sameCorner = static_cast<int>(rrect.getType()) < 4;
    bool interp = false;

    if (sameCorner) {
        const float t = cornerInterp(rrect, 0);
        SkV2 radius;
        if (t > 1e-7f) {
            interp = true;
            radius = setInterpMask(rrect, builder, 0);
        } else {
            const SkVector corner = cornerRadius(rrect, 0);
            radius = {corner.fX * kRadiusScale, corner.fY * kRadiusScale};
        }
        builder.uniform("cropCenter") = SkV2{bounds.centerX(), bounds.centerY()};
        builder.uniform("leftRect") = SkV4{width * 0.5f, height * 0.5f,
                                           width * 0.5f - radius.x,
                                           height * 0.5f - radius.y};
        builder.uniform("cornerTop") = SkV4{radius.x, radius.y, 0.f, 0.f};
    } else {
        SkV2 radii[4];
        for (int i = 0; i < 4; ++i) {
            if (cornerInterp(rrect, i) > 1e-7f) {
                interp = true;
                break;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (interp) {
                radii[i] = setInterpMask(rrect, builder, i);
            } else {
                const SkVector corner = cornerRadius(rrect, i);
                radii[i] = {corner.fX * kRadiusScale, corner.fY * kRadiusScale};
            }
        }
        builder.uniform("rectAndOrigin") = SkV4{width, height, bounds.left(), bounds.top()};
        builder.uniform("cornerTop") =
                SkV4{radii[0].x, radii[0].y, radii[1].x, radii[1].y};
        builder.uniform("cornerBottom") =
                SkV4{radii[2].x, radii[2].y, radii[3].x, radii[3].y};
    }

    builder.uniform("sameCorner") = static_cast<int32_t>(sameCorner ? 1 : 0);
    builder.uniform("useInterpCorner") = interp ? 1.f : 0.f;
    builder.child("maskShader") = maskShaderFor(interp ? mMaskInterp : mMaskNormal);
    builder.child("image") = std::move(image);
    sk_sp<SkShader> shader = builder.makeShader(nullptr);
    if (!shader) {
        ALOGE("SmoothCornerClip: corner makeShader failed");
    }
    return shader;
}

sk_sp<SkShader> SmoothCornerClip::makeCornerStrokeShader(const SkRRect& rrect, float strokeWidth,
                                                         sk_sp<SkShader> image) {
    if (!ensureEffects() || !ensureMasks()) {
        return nullptr;
    }

    SkRuntimeEffectBuilder builder(mStrokeEffect);
    const SkRect& bounds = rrect.rect();
    const float width = rrect.width();
    const float height = rrect.height();
    const float halfStroke = strokeWidth * 0.5f;
    const bool sameCorner = static_cast<int>(rrect.getType()) < 4;
    bool interp = false;

    if (sameCorner) {
        const float t = cornerInterp(rrect, 0);
        float radius;
        if (t > 1e-7f) {
            interp = true;
            radius = setInterpMask(rrect, builder, 0).x;
        } else {
            radius = cornerRadius(rrect, 0).fX * kRadiusScale;
        }
        const float outerWidth = width * 0.5f + halfStroke;
        const float outerHeight = height * 0.5f + halfStroke;
        float innerWidth;
        float innerHeight;
        if (radius <= halfStroke * kRadiusScale) {
            innerWidth = outerWidth - halfStroke * 2.f;
            innerHeight = outerHeight - halfStroke * 2.f;
        } else {
            innerWidth = width * 0.5f - radius;
            innerHeight = height * 0.5f - radius;
        }
        builder.uniform("cropCenter") = SkV2{bounds.centerX(), bounds.centerY()};
        builder.uniform("leftRect") =
                SkV4{outerWidth, outerHeight, innerWidth, innerHeight};
        builder.uniform("corner") = SkV4{halfStroke + radius, 0.f, 0.f, 0.f};
    } else {
        float radii[4];
        for (int i = 0; i < 4; ++i) {
            if (cornerInterp(rrect, i) > 1e-7f) {
                interp = true;
                break;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (interp) {
                radii[i] = setInterpMask(rrect, builder, i).x;
            } else {
                radii[i] = cornerRadius(rrect, i).fX * kRadiusScale;
            }
        }

        const float threshold = halfStroke * kRadiusScale;
        const SkV2 half = {width * 0.5f, height * 0.5f};
        const SkV2 outer = {half.x + halfStroke, half.y + halfStroke};
        SkV2 base[4];
        float clearRadius[4];
        for (int i = 0; i < 4; ++i) {
            const bool toOuter = radii[i] > threshold;
            base[i] = toOuter ? outer : half;
            clearRadius[i] = toOuter ? radii[i] : halfStroke * 2.f;
        }

        // clearRects[i] is the inner rectangle of one corner, signed towards that corner:
        // LT (+,+), RT (-,+), RB (-,-), LB (+,-). Pillow-radius corners follow radii[0..3].
        SkV2 clear[4] = {
                {base[0].x - clearRadius[0], base[0].y - clearRadius[0]},
                {-(base[1].x - clearRadius[1]), base[1].y - clearRadius[1]},
                {-(base[2].x - clearRadius[2]), -(base[2].y - clearRadius[2])},
                {base[3].x - clearRadius[3], -(base[3].y - clearRadius[3])},
        };
        builder.uniform("clearRects").set(clear, 4);
        builder.uniform("rectAndOrigin") =
                SkV4{width + strokeWidth, height + strokeWidth,
                     bounds.left() - halfStroke, bounds.top() - halfStroke};
        builder.uniform("corner") = SkV4{radii[0] + halfStroke, radii[1] + halfStroke,
                                         radii[2] + halfStroke, radii[3] + halfStroke};
        builder.uniform("cropCenter") = SkV2{bounds.centerX(), bounds.centerY()};
    }

    builder.uniform("sameCorner") = static_cast<int32_t>(sameCorner ? 1 : 0);
    builder.uniform("useInterpCorner") = interp ? 1.f : 0.f;
    builder.uniform("strokeWidth") = strokeWidth;
    builder.uniform("radiusOffset") = halfStroke * kRadiusOffsetScale;
    builder.child("maskShader") = maskShaderFor(interp ? mMaskInterp : mMaskNormal);
    builder.child("image") = std::move(image);
    sk_sp<SkShader> shader = builder.makeShader(nullptr);
    if (!shader) {
        ALOGE("SmoothCornerClip: stroke makeShader failed");
    }
    return shader;
}

bool SmoothCornerClip::clip(SkCanvas* canvas, const SkRRect& rrect) {
    if (canvas == nullptr || rrect.isEmpty()) {
        return false;
    }
    if (rrect.getType() == SkRRect::kRect_Type) {
        canvas->clipRect(rrect.rect(), SkClipOp::kIntersect, true);
        return true;
    }
    // MiRenderEngine::clipSmoothCorner keeps the plain arc when the radii meet the half-size.
    const SkVector ul = cornerRadius(rrect, 0);
    const SkVector ur = cornerRadius(rrect, 1);
    const SkVector lr = cornerRadius(rrect, 2);
    const SkVector ll = cornerRadius(rrect, 3);
    if (rrect.width() <= ul.fX + ur.fX || rrect.width() <= lr.fX + ll.fX ||
        rrect.height() <= ul.fY + ll.fY || rrect.height() <= ur.fY + lr.fY) {
        return false;
    }

    sk_sp<SkShader> shader =
            makeCornerShader(rrect, SkShaders::Color(SK_ColorWHITE));
    if (!shader) {
        return false;
    }
    canvas->clipShader(std::move(shader));
    return true;
}

bool SmoothCornerClip::drawBorder(SkCanvas* canvas, const SkRRect& rrect, float strokeWidth,
                                  const SkColor4f& color) {
    if (canvas == nullptr || rrect.isEmpty() || strokeWidth <= 0.f) {
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        const SkVector radius = cornerRadius(rrect, i);
        if (std::abs(radius.fX - radius.fY) > 0.0001f) {
            return false;
        }
    }

    sk_sp<SkShader> shader =
            makeCornerStrokeShader(rrect, strokeWidth, SkShaders::Color(color, nullptr));
    if (!shader) {
        return false;
    }
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setShader(std::move(shader));
    paint.setStyle(SkPaint::kStrokeAndFill_Style);
    paint.setStrokeWidth(strokeWidth);
    canvas->drawRect(rrect.rect(), paint);
    return true;
}

}  // namespace skia
}  // namespace renderengine
}  // namespace android
