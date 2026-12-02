/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
#pragma once

// LOWA: drawing the DrawingML effects of OOXML chart shapes.
//
// The OOXML chart import (oox/source/drawingml/chart/objectformatter.cxx) and the chart view
// (chart2 PropertyMapper::applyLowaEffects) set shadow, glow, soft edge and line ends on the
// shapes of a chart, and keep gradient / compound (double, triple) lines in the grab bag
// ("LowaChartLineFx", with the core line hidden). Chart shapes are path objects (series, bars, pie
// segments) and rectangles (chart area, plot area), whose primitives draw neither these lines nor
// glow and soft edge; their view contacts use the functions here.

#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <com/sun/star/uno/Sequence.hxx>
#include <rtl/ustring.hxx>

class SdrObject;
class SfxItemSet;
namespace basegfx { class B2DHomMatrix; }
namespace drawinglayer::attribute { class SdrLineFillEffectsTextAttribute; class SdrShadowAttribute; }

namespace drawinglayer::primitive2d
{
/// The gradient / compound line kept in the grab bag ("LowaChartLineFx")
struct LowaLineFx
{
    sal_Int32 mnWidthEmu = 0;
    sal_Int32 mnAngle = 0;
    bool mbPath = false;
    OUString maCompound, maJoin, maCap;
    css::uno::Sequence<double> maOffsets;
    css::uno::Sequence<sal_Int32> maColors, maTransparencies;
};

/// Reads "LowaChartLineFx" from the object's grab bag; false if there is none
bool lowaGetLineFx(const SdrObject& rObject, LowaLineFx& rFx);

/// True if glow or soft edge are set (the core primitives of paths and rectangles draw neither)
bool lowaHasGlowOrSoftEdge(const attribute::SdrLineFillEffectsTextAttribute& rAttribute);

/** Strokes rOutline (model coordinates) with the gradient or compound line, with the line ends
    (arrows) of rItemSet filled the same way; the shaft of an open path is shortened under its arrows.
    Two-stop gradients are blended like Office (linear light, smoothstep). */
Primitive2DContainer lowaCreateLineFx(const SdrObject& rObject, const basegfx::B2DPolyPolygon& rOutline,
                                      const LowaLineFx& rFx, const SfxItemSet& rItemSet);

/** Adds soft edge, glow and then the shadow of rAttribute around rContent (which must have been
    created without shadow), in the order custom shapes use. bWithShadow false leaves the shadow out
    (the caller draws it, see lowaCreateChartAreaShadow). */
Primitive2DContainer lowaEmbedEffects(Primitive2DContainer&& rContent,
                                      const attribute::SdrLineFillEffectsTextAttribute& rAttribute,
                                      bool bWithShadow = true);

/** True if rObject is the chart area (the page background of a chart, named "CID/Page=" by the
    chart view) and has no fill. Office draws the outer shadow of such a chart area as the shadow of
    the whole rectangle, outside of it only; the core draws the shadow of the (empty) fill and line,
    so nothing. */
bool lowaIsChartAreaWithoutFill(const SdrObject& rObject, const SfxItemSet& rItemSet);

/** The outer shadow of the rectangle rObjectMatrix (the unit square transformed) as Office draws it
    for a chart area without fill: the shadow of the filled rectangle, clipped to the outside of the
    rectangle (the inside stays clear, as in PowerPoint's PDF: lowa-poc effects-check/fx2-charts-ppt.pdf). */
Primitive2DContainer lowaCreateChartAreaShadow(const basegfx::B2DHomMatrix& rObjectMatrix,
                                               const attribute::SdrShadowAttribute& rShadow);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
