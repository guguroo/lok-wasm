/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// LOWA: drawing the DrawingML effects of OOXML chart shapes (see lowachartfx.hxx)

#include <sdr/primitive2d/lowachartfx.hxx>
#include <sdr/primitive2d/sdrattributecreator.hxx>
#include <sdr/primitive2d/sdrdecompositiontools.hxx>
#include <sdr/attribute/sdrlinefilleffectstextattribute.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdmodel.hxx>
#include <svl/itemset.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <basegfx/polygon/b2dlinegeometry.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/polygon/b2dpolypolygoncutter.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <basegfx/utils/bgradient.hxx>
#include <com/sun/star/awt/GradientStyle.hpp>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/drawing/LineCap.hpp>
#include <drawinglayer/attribute/fillgradientattribute.hxx>
#include <drawinglayer/attribute/sdrlinestartendattribute.hxx>
#include <drawinglayer/primitive2d/PolyPolygonColorPrimitive2D.hxx>
#include <drawinglayer/primitive2d/PolyPolygonGradientPrimitive2D.hxx>
#include <drawinglayer/primitive2d/maskprimitive2d.hxx>
#include <drawinglayer/primitive2d/unifiedtransparenceprimitive2d.hxx>
#include <drawinglayer/attribute/sdrshadowattribute.hxx>
#include <basegfx/matrix/b2dhommatrix.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <svx/xfillit0.hxx>
#include <tools/color.hxx>

#include <algorithm>
#include <cmath>

namespace drawinglayer::primitive2d
{
namespace
{
/** Two-stop gradients: Office blends the colours in linear light with a smoothstep on the position
    (red -> blue is (186,0,186) in the middle, LibreOffice gives (127,0,128)). Adds intermediate
    stops, as oox fillproperties.cxx (lclAddLinearLightStops) does for fills. */
basegfx::BColorStops lcl_addLinearLightStops(const basegfx::BColorStops& rStops)
{
    constexpr int nSub = 16;
    auto lclToLinear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    auto lclToSrgb = [](double c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055; };
    if (rStops.size() != 2 || rStops[0].getStopColor() == rStops[1].getStopColor())
        return rStops;
    const basegfx::BColorStop& rA = rStops[0];
    const basegfx::BColorStop& rB = rStops[1];
    const double fSpan = rB.getStopOffset() - rA.getStopOffset();
    if (fSpan <= 0.0)
        return rStops;
    const basegfx::BColor& rCA = rA.getStopColor();
    const basegfx::BColor& rCB = rB.getStopColor();
    basegfx::BColorStops aRet;
    aRet.push_back(rA);
    for (int k = 1; k < nSub; ++k)
    {
        const double t = static_cast<double>(k) / nSub;
        const double f = t * t * (3.0 - 2.0 * t);
        auto lclMix = [&](double a, double b) {
            return std::clamp(lclToSrgb(lclToLinear(a) + (lclToLinear(b) - lclToLinear(a)) * f), 0.0, 1.0);
        };
        aRet.emplace_back(rA.getStopOffset() + fSpan * t,
                          basegfx::BColor(lclMix(rCA.getRed(), rCB.getRed()),
                                          lclMix(rCA.getGreen(), rCB.getGreen()),
                                          lclMix(rCA.getBlue(), rCB.getBlue())));
    }
    aRet.push_back(rB);
    return aRet;
}
}

bool lowaGetLineFx(const SdrObject& rObject, LowaLineFx& rFx)
{
    css::uno::Any aGrabBag;
    rObject.GetGrabBagItem(aGrabBag);
    css::uno::Sequence<css::beans::PropertyValue> aProps;
    if (!(aGrabBag >>= aProps))
        return false;
    css::uno::Sequence<css::beans::PropertyValue> aFx;
    for (const auto& rProp : aProps)
        if (rProp.Name == "LowaChartLineFx")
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

/** The shaft of an open path is shortened under its arrows (the custom shape version in
    sdrdecompositiontools.cxx does not). */
Primitive2DContainer lowaCreateLineFx(const SdrObject& rObject, const basegfx::B2DPolyPolygon& rOutline,
                                      const LowaLineFx& rFx, const SfxItemSet& rItemSet)
{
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
    for (basegfx::B2DPolygon aPoly : rOutline)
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
    // (all at once, pairwise: merging one by one into the growing area takes quadratic time)
    auto lcl_stroke = [&](double fFullWidth) {
        basegfx::B2DPolyPolygonVector aAreas;
        aAreas.reserve(aShafts.count());
        for (const auto& rPoly : aShafts)
            aAreas.push_back(basegfx::utils::createNonzeroConform(
                basegfx::utils::createAreaGeometry(rPoly, fFullWidth / 2.0, eJoin, eCap)));
        return basegfx::utils::mergeToSinglePolyPolygon(aAreas);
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
        aStops = lcl_addLinearLightStops(aStops);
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

bool lowaHasGlowOrSoftEdge(const attribute::SdrLineFillEffectsTextAttribute& rAttribute)
{
    return rAttribute.getSoftEdgeRadius() > 0 || !rAttribute.getGlow().isDefault();
}

Primitive2DContainer lowaEmbedEffects(Primitive2DContainer&& rContent,
                                      const attribute::SdrLineFillEffectsTextAttribute& rAttribute,
                                      bool bWithShadow)
{
    Primitive2DContainer aContent(std::move(rContent));
    if (rAttribute.getSoftEdgeRadius() > 0)
        aContent = createEmbeddedSoftEdgePrimitive(std::move(aContent), rAttribute.getSoftEdgeRadius());
    // glow before the shadow, so that the glow casts a shadow too (tdf#132199)
    if (!rAttribute.getGlow().isDefault())
        aContent = createEmbeddedGlowPrimitive(std::move(aContent), rAttribute.getGlow());
    if (bWithShadow && !rAttribute.getShadow().isDefault())
        aContent = createEmbeddedShadowPrimitive(std::move(aContent), rAttribute.getShadow());
    return aContent;
}

bool lowaIsChartAreaWithoutFill(const SdrObject& rObject, const SfxItemSet& rItemSet)
{
    // chart2 ChartView formatPage: ObjectIdentifier::createClassifiedIdentifier( OBJECTTYPE_PAGE, u"" )
    if (!rObject.GetName().startsWith("CID/Page="))
        return false;
    return rItemSet.Get(XATTR_FILLSTYLE).GetValue() == css::drawing::FillStyle_NONE;
}

Primitive2DContainer lowaCreateChartAreaShadow(const basegfx::B2DHomMatrix& rObjectMatrix,
                                               const attribute::SdrShadowAttribute& rShadow)
{
    if (rShadow.isDefault())
        return Primitive2DContainer();

    // the filled rectangle casts the shadow
    basegfx::B2DPolygon aRect(basegfx::utils::createUnitPolygon());
    aRect.transform(rObjectMatrix);
    const Primitive2DContainer aFilled{ Primitive2DReference(new PolyPolygonColorPrimitive2D(
        basegfx::B2DPolyPolygon(aRect), basegfx::BColor(0.0, 0.0, 0.0))) };
    Primitive2DContainer aShadowAndContent(createEmbeddedShadowPrimitive(
        Primitive2DContainer(aFilled), rShadow, rObjectMatrix, &aFilled));
    // the first is the shadow, the last the filled rectangle itself (not drawn)
    if (aShadowAndContent.size() < 2)
        return Primitive2DContainer();
    Primitive2DContainer aShadow;
    for (size_t i = 0; i + 1 < aShadowAndContent.size(); ++i)
        aShadow.push_back(aShadowAndContent[i]);

    // only outside of the rectangle: a frame around the shadow with the rectangle as its hole. The
    // frame must not reach further than the shadow, since its range becomes the bound rectangle of
    // the chart area, and a larger one makes the chart drawn smaller in its frame
    const basegfx::B2DRange aRectRange(aRect.getB2DRange());
    basegfx::B2DRange aShadowRange(aRectRange);
    aShadowRange.transform(basegfx::utils::createTranslateB2DHomMatrix(rShadow.getOffset()));
    aShadowRange.grow(rShadow.getBlur() + 1.0);
    basegfx::B2DRange aOuterRange(aRectRange);
    aOuterRange.expand(aShadowRange);
    basegfx::B2DPolygon aOuter(basegfx::utils::createPolygonFromRect(aOuterRange));
    basegfx::B2DPolygon aHole(aRect);
    if (basegfx::utils::getOrientation(aOuter) == basegfx::utils::getOrientation(aHole))
        aHole.flip();
    basegfx::B2DPolyPolygon aMask(aOuter);
    aMask.append(aHole);
    return Primitive2DContainer{ Primitive2DReference(new MaskPrimitive2D(std::move(aMask), std::move(aShadow))) };
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
