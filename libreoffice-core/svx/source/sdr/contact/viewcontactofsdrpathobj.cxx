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


#include <sdr/contact/viewcontactofsdrpathobj.hxx>
#include <svx/svdopath.hxx>
#include <sdr/primitive2d/sdrattributecreator.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <sdr/primitive2d/sdrpathprimitive2d.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <osl/diagnose.h>
#include <unotools/configmgr.hxx>
#include <vcl/canvastools.hxx>
#include <sdr/primitive2d/sdrdecompositiontools.hxx>
#include <basegfx/polygon/b2dlinegeometry.hxx>
#include <basegfx/polygon/b2dpolypolygoncutter.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/utils/bgradient.hxx>
#include <com/sun/star/awt/GradientStyle.hpp>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/drawing/LineCap.hpp>
#include <drawinglayer/attribute/fillgradientattribute.hxx>
#include <drawinglayer/attribute/sdrlinestartendattribute.hxx>
#include <algorithm>
#include <drawinglayer/primitive2d/PolyPolygonColorPrimitive2D.hxx>
#include <drawinglayer/primitive2d/PolyPolygonGradientPrimitive2D.hxx>
#include <drawinglayer/primitive2d/unifiedtransparenceprimitive2d.hxx>
#include <svx/svdmodel.hxx>
#include <tools/color.hxx>

namespace sdr::contact
{
        ViewContactOfSdrPathObj::ViewContactOfSdrPathObj(SdrPathObj& rPathObj)
        :   ViewContactOfTextObj(rPathObj)
        {
        }

        ViewContactOfSdrPathObj::~ViewContactOfSdrPathObj()
        {
        }

        /// return true if polycount == 1
        static bool ensureGeometry(basegfx::B2DPolyPolygon& rUnitPolyPolygon)
        {
            sal_uInt32 nPolyCount(rUnitPolyPolygon.count());
            sal_uInt32 nPointCount(0);

            for(auto const& rPolygon : std::as_const(rUnitPolyPolygon))
            {
                nPointCount += rPolygon.count();
                // return early if we definitely have geometry
                if (nPointCount > 1)
                    return nPolyCount == 1;
            }

            if(!nPointCount)
            {
                OSL_FAIL("PolyPolygon object without geometry detected, this should not be created (!)");
                basegfx::B2DPolygon aFallbackLine;
                aFallbackLine.append(basegfx::B2DPoint(0.0, 0.0));
                aFallbackLine.append(basegfx::B2DPoint(1000.0, 1000.0));
                rUnitPolyPolygon = basegfx::B2DPolyPolygon(aFallbackLine);

                nPolyCount = 1;
            }

            return nPolyCount == 1;
        }

        namespace
        {
            /// LOWA: the gradient / compound line that the OOXML chart import kept in the grab bag
            struct LowaLineFx
            {
                sal_Int32 mnWidthEmu = 0;
                sal_Int32 mnAngle = 0;
                bool mbPath = false;
                OUString maCompound, maJoin, maCap;
                css::uno::Sequence<double> maOffsets;
                css::uno::Sequence<sal_Int32> maColors, maTransparencies;
            };

            bool lcl_getLowaLineFx(const SdrObject& rObject, LowaLineFx& rFx)
            {
                css::uno::Any aGrabBag;
                rObject.GetGrabBagItem(aGrabBag);
                css::uno::Sequence<css::beans::PropertyValue> aProps;
                if (!(aGrabBag >>= aProps))
                    return false;
                css::uno::Sequence<css::beans::PropertyValue> aFx;
                for (const auto& rProp : aProps)
                    if (rProp.Name == "LowaLineFx")
                        rProp.Value >>= aFx;
                for (const auto& rProp : aFx)
                {
                    if (rProp.Name == "WidthEmu") rProp.Value >>= rFx.mnWidthEmu;
                    else if (rProp.Name == "Compound") rProp.Value >>= rFx.maCompound;
                    else if (rProp.Name == "Join") rProp.Value >>= rFx.maJoin;
                    else if (rProp.Name == "Cap") rProp.Value >>= rFx.maCap;
                    else if (rProp.Name == "Offsets") rProp.Value >>= rFx.maOffsets;
                    else if (rProp.Name == "Colors") rProp.Value >>= rFx.maColors;
                    else if (rProp.Name == "Transparencies") rProp.Value >>= rFx.maTransparencies;
                    else if (rProp.Name == "Angle") rProp.Value >>= rFx.mnAngle;
                    else if (rProp.Name == "Path") rProp.Value >>= rFx.mbPath;
                }
                return rFx.maColors.hasElements() && rFx.maOffsets.getLength() == rFx.maColors.getLength();
            }

            /** LOWA: stroke the path with a gradient or a compound (double, triple) line, with the
                line ends (arrows) of the item set filled the same way. Used for the shapes of OOXML
                charts (oox objectformatter.cxx puts "LowaLineFx" in the grab bag and hides the core
                line). Like the custom shape version in sdrdecompositiontools.cxx, but the shaft of an
                open path is shortened under its arrows. */
            drawinglayer::primitive2d::Primitive2DContainer lcl_createLowaLineFx(
                const SdrPathObj& rObject, const LowaLineFx& rFx, const SfxItemSet& rItemSet)
            {
                using namespace drawinglayer::primitive2d;
                const double fEmuToModel(
                    rObject.getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                        ? 1.0 / 635.0 : 1.0 / 360.0);
                // a hairline (width 0) is drawn one pixel wide by Office; use 0.75 pt
                const double fWidth(std::max(rFx.mnWidthEmu, sal_Int32(9525)) * fEmuToModel);
                const basegfx::B2DLineJoin eJoin(rFx.maJoin == "bevel"   ? basegfx::B2DLineJoin::Bevel
                                                 : rFx.maJoin == "miter" ? basegfx::B2DLineJoin::Miter
                                                                         : basegfx::B2DLineJoin::Round);
                const css::drawing::LineCap eCap(rFx.maCap == "rnd"  ? css::drawing::LineCap_ROUND
                                                 : rFx.maCap == "sq" ? css::drawing::LineCap_SQUARE
                                                                     : css::drawing::LineCap_BUTT);
                const drawinglayer::attribute::SdrLineStartEndAttribute aStartEnd(
                    createNewSdrLineStartEndAttribute(rItemSet, fWidth));

                // shafts (shortened under the arrows) and arrow heads
                basegfx::B2DPolyPolygon aShafts;
                basegfx::B2DPolyPolygon aArrows;
                for (basegfx::B2DPolygon aPoly : rObject.GetPathPoly())
                {
                    aPoly.removeDoublePoints();
                    if (aPoly.count() > 2 && !aPoly.isClosed()
                        && aPoly.getB2DPoint(0).equal(aPoly.getB2DPoint(aPoly.count() - 1)))
                        basegfx::utils::closeWithGeometryChange(aPoly);
                    if (!aPoly.isClosed() && aPoly.count() > 1 && !aStartEnd.isDefault())
                    {
                        const double fLength(basegfx::utils::getLength(aPoly));
                        double fStart(0.0), fEnd(0.0), fStartOverlap(0.0), fEndOverlap(0.0);
                        if (aStartEnd.isStartActive())
                        {
                            aArrows.append(basegfx::utils::createAreaGeometryForLineStartEnd(
                                aPoly, aStartEnd.getStartPolyPolygon(), true, aStartEnd.getStartWidth(),
                                fLength, aStartEnd.isStartCentered() ? 0.5 : 0.0, &fStart));
                            fStartOverlap = aStartEnd.getStartWidth() / 15.0;
                        }
                        if (aStartEnd.isEndActive())
                        {
                            aArrows.append(basegfx::utils::createAreaGeometryForLineStartEnd(
                                aPoly, aStartEnd.getEndPolyPolygon(), false, aStartEnd.getEndWidth(),
                                fLength, aStartEnd.isEndCentered() ? 0.5 : 0.0, &fEnd));
                            fEndOverlap = aStartEnd.getEndWidth() / 15.0;
                        }
                        if (fStart != 0.0 || fEnd != 0.0)
                            aPoly = basegfx::utils::getSnippetAbsolute(
                                aPoly, fStart - fStartOverlap, fLength - fEnd + fEndOverlap, fLength);
                    }
                    aShafts.append(aPoly);
                }

                // each stroke is made nonzero-conform and merged, so overlaps do not cancel out
                auto lcl_stroke = [&](double fFullWidth) {
                    basegfx::B2DPolyPolygon aArea;
                    for (const auto& rPoly : aShafts)
                        aArea = basegfx::utils::solvePolygonOperationOr(
                            aArea, basegfx::utils::createNonzeroConform(
                                       basegfx::utils::createAreaGeometry(rPoly, fFullWidth / 2.0, eJoin, eCap)));
                    return aArea;
                };
                basegfx::B2DPolyPolygon aLineArea(lcl_stroke(fWidth));
                // compound lines leave stripes out (thickThin and thinThick drawn like dbl)
                if (rFx.maCompound == "dbl" || rFx.maCompound == "thickThin" || rFx.maCompound == "thinThick")
                    aLineArea = basegfx::utils::solvePolygonOperationDiff(aLineArea, lcl_stroke(fWidth / 3.0));
                else if (rFx.maCompound == "tri")
                    aLineArea = basegfx::utils::solvePolygonOperationOr(
                        basegfx::utils::solvePolygonOperationDiff(aLineArea, lcl_stroke(fWidth * 3.0 / 5.0)),
                        lcl_stroke(fWidth / 5.0));
                if (aArrows.count())
                    aLineArea = basegfx::utils::solvePolygonOperationOr(
                        aLineArea, basegfx::utils::createNonzeroConform(aArrows));
                if (!aLineArea.count())
                    return Primitive2DContainer();

                Primitive2DContainer aLine;
                if (rFx.maColors.getLength() == 1)
                {
                    aLine.push_back(Primitive2DReference(new PolyPolygonColorPrimitive2D(
                        aLineArea, ::Color(ColorTransparency, rFx.maColors[0]).getBColor())));
                }
                else
                {
                    basegfx::BColorStops aStops;
                    for (sal_Int32 i = 0; i < rFx.maColors.getLength(); ++i)
                        aStops.emplace_back(std::clamp(rFx.maOffsets[i], 0.0, 1.0),
                                            ::Color(ColorTransparency, rFx.maColors[i]).getBColor());
                    // DrawingML lin ang (clockwise from the x axis) -> LibreOffice angle
                    // (counterclockwise from top to bottom), as oox does for fills
                    const double fAngle(basegfx::deg2rad(90.0 - rFx.mnAngle / 60000.0));
                    const drawinglayer::attribute::FillGradientAttribute aGradient(
                        rFx.mbPath ? css::awt::GradientStyle_RADIAL : css::awt::GradientStyle_LINEAR,
                        0.0, 0.5, 0.5, rFx.mbPath ? 0.0 : fAngle, aStops);
                    basegfx::B2DRange aDefinition(aLineArea.getB2DRange());
                    aLine.push_back(Primitive2DReference(
                        new PolyPolygonGradientPrimitive2D(aLineArea, aDefinition, aGradient)));
                }
                // one transparency for the whole line (the first stop's)
                const double fTransparence(rFx.maTransparencies.hasElements()
                                               ? std::clamp(rFx.maTransparencies[0] / 100.0, 0.0, 1.0)
                                               : 0.0);
                if (fTransparence > 0.0)
                    aLine = Primitive2DContainer{ Primitive2DReference(
                        new UnifiedTransparencePrimitive2D(std::move(aLine), fTransparence)) };
                return aLine;
            }
        }

        void ViewContactOfSdrPathObj::createViewIndependentPrimitive2DSequence(drawinglayer::primitive2d::Primitive2DDecompositionVisitor& rVisitor) const
        {
            const SfxItemSet& rItemSet = GetPathObj().GetMergedItemSet();
            const drawinglayer::attribute::SdrLineFillEffectsTextAttribute aAttribute(
                drawinglayer::primitive2d::createNewSdrLineFillEffectsTextAttribute(
                    rItemSet,
                    GetPathObj().getText(0),
                    false));
            basegfx::B2DPolyPolygon aUnitPolyPolygon(GetPathObj().GetPathPoly());
            bool bPolyCountIsOne(ensureGeometry(aUnitPolyPolygon));

            // prepare object transformation and unit polygon (direct model data)
            basegfx::B2DHomMatrix aObjectMatrix;
            basegfx::B2DPolyPolygon aUnitDefinitionPolyPolygon;
            const bool bIsLine(
                !aUnitPolyPolygon.areControlPointsUsed()
                && bPolyCountIsOne
                && 2 == aUnitPolyPolygon.getB2DPolygon(0).count());

            if(bIsLine)
            {
                // special handling for single line mode (2 points)
                const basegfx::B2DPolygon & rSubPolygon(aUnitPolyPolygon.getB2DPolygon(0));
                const basegfx::B2DPoint aStart(rSubPolygon.getB2DPoint(0));
                const basegfx::B2DPoint aEnd(rSubPolygon.getB2DPoint(1));
                const basegfx::B2DVector aLine(aEnd - aStart);

                // #i102548# create new unit polygon for line (horizontal)
                static const basegfx::B2DPolygon aNewPolygon{basegfx::B2DPoint(0.0, 0.0), basegfx::B2DPoint(1.0, 0.0)};
                aUnitPolyPolygon.setB2DPolygon(0, aNewPolygon);

                // #i102548# fill objectMatrix with rotation and offset (no shear for lines)
                aObjectMatrix = basegfx::utils::createScaleShearXRotateTranslateB2DHomMatrix(
                    aLine.getLength(), 1.0,
                    0.0,
                    atan2(aLine.getY(), aLine.getX()),
                    aStart.getX(), aStart.getY());
            }
            else
            {
                // #i102548# create unscaled, unsheared, unrotated and untranslated polygon
                // (unit polygon) by creating the object matrix and back-transforming the polygon
                const basegfx::B2DRange aObjectRange(basegfx::utils::getRange(aUnitPolyPolygon));
                const GeoStat& rGeoStat(GetPathObj().GetGeoStat());
                const double fWidth(aObjectRange.getWidth());
                const double fHeight(aObjectRange.getHeight());
                const double fScaleX(basegfx::fTools::equalZero(fWidth) ? 1.0 : fWidth);
                const double fScaleY(basegfx::fTools::equalZero(fHeight) ? 1.0 : fHeight);

                aObjectMatrix = basegfx::utils::createScaleShearXRotateTranslateB2DHomMatrix(
                    fScaleX, fScaleY,
                    -rGeoStat.mfTanShearAngle,
                    rGeoStat.m_nRotationAngle ? toRadians(36000_deg100 - rGeoStat.m_nRotationAngle) : 0.0,
                    aObjectRange.getMinX(), aObjectRange.getMinY());

                // create unit polygon from object's absolute path
                basegfx::B2DHomMatrix aInverse(aObjectMatrix);
                aInverse.invert();
                aUnitPolyPolygon.transform(aInverse);

                // OperationSmiley: Check if a FillGeometryDefiningShape is set
                const SdrObject* pFillGeometryDefiningShape(GetPathObj().getFillGeometryDefiningShape());

                if(nullptr != pFillGeometryDefiningShape)
                {
                    // If yes, get it's BoundRange and use as defining Geometry for the FillStyle.
                    // If no, aUnitDefinitionPolyPolygon will just be empty and thus be interpreted
                    // as unused.
                    // Using SnapRect will make the FillDefinition to always be extended e.g.
                    // for rotated/sheared objects.
                    const tools::Rectangle& rSnapRect(pFillGeometryDefiningShape->GetSnapRect());

                    aUnitDefinitionPolyPolygon.append(
                        basegfx::utils::createPolygonFromRect(
                                vcl::unotools::b2DRectangleFromRectangle(rSnapRect)));

                    // use same coordinate system as the shape geometry -> this
                    // makes it relative to shape's unit geometry and thus freely
                    // transformable with the shape
                    aUnitDefinitionPolyPolygon.transform(aInverse);
                }
            }

            // LOWA: DrawingML effects of OOXML chart shapes (oox objectformatter.cxx, chart2
            // PropertyMapper::applyLowaEffects): gradient / compound lines with their arrows, soft
            // edge and glow, which SdrPathPrimitive2D does not draw. The shadow then is the shadow
            // of all of it.
            LowaLineFx aLowaLineFx;
            const bool bLowaLineFx(lcl_getLowaLineFx(GetPathObj(), aLowaLineFx));
            const sal_Int32 nSoftEdgeRadius(aAttribute.getSoftEdgeRadius());
            const bool bGlow(!aAttribute.getGlow().isDefault());
            if (bLowaLineFx || nSoftEdgeRadius > 0 || bGlow)
            {
                using namespace drawinglayer::primitive2d;
                const drawinglayer::attribute::SdrLineFillEffectsTextAttribute aAttributeNoShadow(
                    createNewSdrLineFillEffectsTextAttribute(rItemSet, GetPathObj().getText(0), false, true));
                Primitive2DContainer aContent{ Primitive2DReference(new SdrPathPrimitive2D(
                    aObjectMatrix, aAttributeNoShadow, std::move(aUnitPolyPolygon),
                    std::move(aUnitDefinitionPolyPolygon))) };
                if (bLowaLineFx)
                    aContent.append(lcl_createLowaLineFx(GetPathObj(), aLowaLineFx, rItemSet));
                if (nSoftEdgeRadius > 0)
                    aContent = createEmbeddedSoftEdgePrimitive(std::move(aContent), nSoftEdgeRadius);
                if (bGlow)
                    aContent = createEmbeddedGlowPrimitive(std::move(aContent), aAttribute.getGlow());
                if (!aAttribute.getShadow().isDefault())
                    aContent = createEmbeddedShadowPrimitive(std::move(aContent), aAttribute.getShadow());
                for (auto& rPrimitive : aContent)
                    rVisitor.visit(rPrimitive);
                return;
            }

            // create primitive. Always create primitives to allow the decomposition of
            // SdrPathPrimitive2D to create needed invisible elements for HitTest and/or BoundRect
            const drawinglayer::primitive2d::Primitive2DReference xReference(
                new drawinglayer::primitive2d::SdrPathPrimitive2D(
                    aObjectMatrix,
                    aAttribute,
                    std::move(aUnitPolyPolygon),
                    std::move(aUnitDefinitionPolyPolygon)));

            rVisitor.visit(xReference);
        }

} // end of namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
