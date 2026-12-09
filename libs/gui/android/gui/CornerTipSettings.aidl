/**
 * Copyright (c) 2026, Edith AOSP
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

package android.gui;

/**
 * HyperOS's per-corner "corner tip": the small arc a floating window shows at its bottom corners
 * while it can be resized.
 *
 * <p>The field set and order are recovered from the shipped HyperOS SurfaceFlinger
 * ({@code CornerTipState::operator==} in {@code libsurfaceflinger.so}), which compares, in this
 * order, {@code centerX}, a three-component colour, {@code alpha}, {@code radius},
 * {@code thickness} and {@code degreeRange}. The layout matters: SurfaceFlinger reads the same
 * values that the Shell animates through
 * {@code MultiTaskingCornerTipAndStrokeFolmeControl.FOLME_TIPS_*}.
 *
 * <p>Nothing is drawn unless {@code scale * alpha > 0}, {@code radius > 0.01},
 * {@code thickness > 0.01} and {@code degreeRange > 0.01}
 * ({@code MiRenderEngine::drawCornerTips}); a zeroed state therefore means "no tip".
 *
 * @hide
 */
parcelable CornerTipSettings {
    /** Horizontal position of the arc's centre, in the layer's own (unscaled) pixels. */
    float centerX;
    /** Space is sRGB, not premultiplied, bit pattern is 0xAARRGGBB. */
    int color;
    /** Opacity multiplier; the tip is skipped entirely at zero. */
    float alpha;
    /** Radius of the stroked arc, in unscaled layer pixels. */
    float radius;
    /** Stroke width of the arc, in unscaled layer pixels. */
    float thickness;
    /**
     * Extent of the swept arc, in degrees. HyperOS passes 54.0 for a floating window; the value is
     * carried rather than hard-coded so the Shell can animate it.
     */
    float degreeRange;
}
