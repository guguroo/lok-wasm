/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// LOWA: text painted with a gradient, a pattern, no fill and/or an outline (DrawingML text fill and
// outline, docx w14:textFill/textOutline). LibreOffice text has a single color, so the importers
// register the paint here and give the text a "marker" color; the PDF export paints text of a
// marker color with its registered paint, keeping it text.

#pragma once

#include <vcl/dllapi.h>
#include <vcl/graph.hxx>
#include <tools/color.hxx>
#include <sal/types.h>

#include <array>
#include <utility>
#include <vector>

namespace vcl::lowa
{
struct TextPaintFill
{
    enum class Kind
    {
        Solid,
        Gradient,
        Pattern,
        Picture,
        None
    };
    Kind meKind = Kind::Solid;
    Color maColor; // Solid
    std::vector<std::pair<double, Color>> maStops; // Gradient: offsets 0..1, ascending
    double mfAngle = 0.0; // Gradient: DrawingML lin ang in degrees (clockwise from the x axis)
    bool mbPath = false; // Gradient: path (drawn radial) instead of linear
    Color maPatternFore; // Pattern
    Color maPatternBack;
    std::array<sal_uInt8, 64> maPatternBits{}; // Pattern: 8x8, row by row from the top, 1 = fore
    Graphic maPicture; // Picture: stretched over the line
    bool operator==(const TextPaintFill&) const = default;
};

/// Effects drawn around painted text (docx w14 effects), approximated with layered shapes
struct TextPaintEffects
{
    double mfGlowRadius = 0.0; // points; 0 = no glow
    Color maGlowColor;
    double mfGlowAlpha = 1.0; // opacity 0..1
    bool mbShadow = false;
    double mfShadowBlur = 0.0, mfShadowDist = 0.0, mfShadowDir = 0.0; // points, points, degrees
    Color maShadowColor;
    double mfShadowAlpha = 1.0;
    bool mbReflection = false;
    double mfReflStartAlpha = 0.5, mfReflEndAlpha = 0.0, mfReflEndPos = 1.0, mfReflDist = 0.0; // dist in points
    bool operator==(const TextPaintEffects&) const = default;
};

struct TextPaint
{
    TextPaintFill maFill;
    bool mbOutline = false;
    double mfOutlineWidth = 0.0; // points
    TextPaintFill maOutline; // Solid or Gradient
    /// Gradients and pictures span the whole line (PowerPoint, Excel) instead of the run's part
    /// of the line (Word)
    bool mbWholeLine = false;
    TextPaintEffects maEffects;
    bool operator==(const TextPaint&) const = default;
};

/// Registers rPaint and returns the marker color for it (close to aPreferred).
VCL_DLLPUBLIC Color registerTextPaint(const TextPaint& rPaint, Color aPreferred);
/// The paint registered for a marker color, or nullptr.
VCL_DLLPUBLIC const TextPaint* findTextPaint(Color aColor);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
