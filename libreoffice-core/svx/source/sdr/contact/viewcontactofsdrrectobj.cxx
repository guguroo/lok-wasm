/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include <sdr/contact/viewcontactofsdrrectobj.hxx>
#include <svx/svdorect.hxx>
#include <sdr/primitive2d/sdrattributecreator.hxx>
#include <sdr/primitive2d/sdrrectangleprimitive2d.hxx>
#include <svl/itemset.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <svx/svdmodel.hxx>
#include <vcl/canvastools.hxx>
#include <svx/sdmetitm.hxx>
#include <sdr/primitive2d/lowachartfx.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>

namespace sdr::contact {

ViewContactOfSdrRectObj::ViewContactOfSdrRectObj(SdrRectObj& rRectObj)
:   ViewContactOfTextObj(rRectObj)
{
}

ViewContactOfSdrRectObj::~ViewContactOfSdrRectObj()
{
}

void ViewContactOfSdrRectObj::createViewIndependentPrimitive2DSequence(drawinglayer::primitive2d::Primitive2DDecompositionVisitor& rVisitor) const
{
    const SfxItemSet& rItemSet = GetRectObj().GetMergedItemSet();
    const drawinglayer::attribute::SdrLineFillEffectsTextAttribute aAttribute(
        drawinglayer::primitive2d::createNewSdrLineFillEffectsTextAttribute(
            rItemSet,
            GetRectObj().getText(0),
            false));

    // take unrotated snap rect (direct model data) for position and size
    const tools::Rectangle aRectangle(GetRectObj().GetGeoRect());
    const ::basegfx::B2DRange aObjectRange = vcl::unotools::b2DRectangleFromRectangle(aRectangle);

    const GeoStat& rGeoStat(GetRectObj().GetGeoStat());

    // fill object matrix
    basegfx::B2DHomMatrix aObjectMatrix(basegfx::utils::createScaleShearXRotateTranslateB2DHomMatrix(
        aObjectRange.getWidth(), aObjectRange.getHeight(),
        -rGeoStat.mfTanShearAngle,
        rGeoStat.m_nRotationAngle ? toRadians(36000_deg100 - rGeoStat.m_nRotationAngle) : 0.0,
        aObjectRange.getMinX(), aObjectRange.getMinY()));

    // calculate corner radius
    sal_uInt32 nCornerRadius(rItemSet.Get(SDRATTR_CORNER_RADIUS).GetValue());
    double fCornerRadiusX;
    double fCornerRadiusY;
    drawinglayer::primitive2d::calculateRelativeCornerRadius(nCornerRadius, aObjectRange, fCornerRadiusX, fCornerRadiusY);

    // #i105856# use knowledge about pickthrough from the model
    const bool bPickThroughTransparentTextFrames(GetRectObj().getSdrModelFromSdrObject().IsPickThroughTransparentTextFrames());

    // LOWA: DrawingML effects of the OOXML chart area and plot area (oox objectformatter.cxx, chart2
    // PropertyMapper::applyLowaEffects): gradient / compound frame lines, glow and soft edge, which
    // SdrRectanglePrimitive2D does not draw, and the shadow of a chart area without fill
    // (lowachartfx.hxx). Only for rectangles without text.
    drawinglayer::primitive2d::LowaLineFx aLowaLineFx;
    const bool bLowaLineFx(drawinglayer::primitive2d::lowaGetLineFx(GetRectObj(), aLowaLineFx));
    // the effects also for a line without core line and fill (the line fx hides the core line)
    const drawinglayer::attribute::SdrLineFillEffectsTextAttribute aLowaEffects(
        drawinglayer::primitive2d::createNewSdrLineFillEffectsTextAttribute(rItemSet, GetRectObj().getText(0), true));
    // a chart area without fill casts the shadow of the whole rectangle in Office (lowachartfx.hxx)
    const bool bLowaAreaShadow(!aLowaEffects.getShadow().isDefault()
        && drawinglayer::primitive2d::lowaIsChartAreaWithoutFill(GetRectObj(), rItemSet));
    if ((bLowaLineFx || bLowaAreaShadow || drawinglayer::primitive2d::lowaHasGlowOrSoftEdge(aLowaEffects))
        && !GetRectObj().HasText())
    {
        using namespace drawinglayer::primitive2d;
        const drawinglayer::attribute::SdrLineFillEffectsTextAttribute aAttributeNoShadow(
            createNewSdrLineFillEffectsTextAttribute(rItemSet, GetRectObj().getText(0), false, true));
        Primitive2DContainer aContent{ Primitive2DReference(new SdrRectanglePrimitive2D(
            aObjectMatrix, aAttributeNoShadow, fCornerRadiusX, fCornerRadiusY,
            GetRectObj().IsTextFrame() && !bPickThroughTransparentTextFrames)) };
        if (bLowaLineFx)
        {
            // the outline of the rectangle in model coordinates
            basegfx::B2DPolygon aOutline(basegfx::utils::createPolygonFromRect(
                basegfx::B2DRange(0.0, 0.0, 1.0, 1.0), fCornerRadiusX, fCornerRadiusY));
            aOutline.transform(aObjectMatrix);
            aContent.append(lowaCreateLineFx(GetRectObj(), basegfx::B2DPolyPolygon(aOutline),
                                             aLowaLineFx, rItemSet));
        }
        aContent = lowaEmbedEffects(std::move(aContent), aLowaEffects, !bLowaAreaShadow);
        if (bLowaAreaShadow)
        {
            // the shadow behind everything else
            Primitive2DContainer aShadow(lowaCreateChartAreaShadow(aObjectMatrix, aLowaEffects.getShadow()));
            aShadow.append(std::move(aContent));
            aContent = std::move(aShadow);
        }
        for (auto& rPrimitive : aContent)
            rVisitor.visit(rPrimitive);
        return;
    }

    // create primitive. Always create primitives to allow the decomposition of
    // SdrRectanglePrimitive2D to create needed invisible elements for HitTest and/or BoundRect
    const drawinglayer::primitive2d::Primitive2DReference xReference(
        new drawinglayer::primitive2d::SdrRectanglePrimitive2D(
            aObjectMatrix,
            aAttribute,
            fCornerRadiusX,
            fCornerRadiusY,
            // #i105856# use fill for HitTest when TextFrame and not PickThrough
            GetRectObj().IsTextFrame() && !bPickThroughTransparentTextFrames));

    rVisitor.visit(xReference);
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
