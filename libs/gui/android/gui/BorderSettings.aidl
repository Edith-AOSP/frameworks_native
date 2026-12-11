/**
 * Copyright (c) 2025, The Android Open Source Project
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

/** @hide */
parcelable BorderSettings {
    float strokeWidth;
    // Space is sRGB, not premultiplied, bit pattern is 0xAARRGGBB.
    int color;
    // Draw this stroke from the same continuous-curvature rounded-rectangle SDF that clips a
    // freeform window, instead of from circular arcs (BoxShadowUtils::drawBorder). Only the
    // floating-window stroke sets it: a circular arc against a smooth clip leaves a sliver where
    // the two shapes diverge near the tangent point (FFP-140). Every other border - PiP, bubbles,
    // split - leaves this false and renders exactly as before.
    boolean smoothCorners;
}
