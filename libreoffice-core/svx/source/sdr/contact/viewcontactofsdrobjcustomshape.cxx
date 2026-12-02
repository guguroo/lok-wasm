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

#include <sdr/contact/viewcontactofsdrobjcustomshape.hxx>
#include <cmath>
#include <editeng/eeitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <svx/svdoashp.hxx>
#include <svx/sdooitm.hxx>
#include <sdr/primitive2d/sdrattributecreator.hxx>
#include <sdr/primitive2d/sdrcustomshapeprimitive2d.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <svx/obj3d.hxx>
#include <vcl/canvastools.hxx>
#include <sdr/primitive2d/sdrdecompositiontools.hxx>
#include <drawinglayer/primitive2d/glowprimitive2d.hxx>
#include <drawinglayer/primitive2d/softedgeprimitive2d.hxx>
#include <drawinglayer/primitive2d/shadowprimitive2d.hxx>
#include <drawinglayer/primitive2d/unifiedtransparenceprimitive2d.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/transparenceprimitive2d.hxx>
#include <drawinglayer/primitive2d/PolyPolygonColorPrimitive2D.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <drawinglayer/attribute/sdrlineattribute.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <svx/svdmodel.hxx>


namespace sdr::contact
{
        ViewContactOfSdrObjCustomShape::ViewContactOfSdrObjCustomShape(SdrObjCustomShape& rCustomShape)
        :   ViewContactOfTextObj(rCustomShape)
        {
        }

        ViewContactOfSdrObjCustomShape::~ViewContactOfSdrObjCustomShape()
        {
        }

        basegfx::B2DRange ViewContactOfSdrObjCustomShape::getCorrectedTextBoundRect() const
        {
            const tools::Rectangle aObjectBound(GetCustomShapeObj().GetGeoRect());
            tools::Rectangle aTextBound(aObjectBound);
            GetCustomShapeObj().GetTextBounds(aTextBound);
            basegfx::B2DRange aTextRange = vcl::unotools::b2DRectangleFromRectangle(aTextBound);
            const basegfx::B2DRange aObjectRange = vcl::unotools::b2DRectangleFromRectangle(aObjectBound);

            // no need to correct if no extra text range
            if(aTextRange != aObjectRange)
            {
                const GeoStat& rGeoStat(GetCustomShapeObj().GetGeoStat());

                // only correct when rotation and/or shear is used
                if(rGeoStat.m_nShearAngle || rGeoStat.m_nRotationAngle )
                {
                    // text range needs to be corrected by
                    // aObjectRange.getCenter() - aRotObjectRange.getCenter() since it's
                    // defined differently by using rotation around object center. Start
                    // with positive part
                    basegfx::B2DVector aTranslation(aObjectRange.getCenter());

                    // get rotated and sheared object's range
                    basegfx::B2DRange aRotObjectRange(aObjectRange);
                    basegfx::B2DHomMatrix aRotMatrix;

                    aRotMatrix.translate(-aObjectRange.getMinimum().getX(), -aObjectRange.getMinimum().getY());

                    if(rGeoStat.m_nShearAngle)
                    {
                        aRotMatrix.shearX(-rGeoStat.mfTanShearAngle);
                    }

                    if(rGeoStat.m_nRotationAngle)
                    {
                        aRotMatrix.rotate(toRadians(36000_deg100 - rGeoStat.m_nRotationAngle));
                    }

                    aRotMatrix.translate(aObjectRange.getMinimum().getX(), aObjectRange.getMinimum().getY());
                    aRotObjectRange.transform(aRotMatrix);

                    // add negative translation part
                    aTranslation -= aRotObjectRange.getCenter();

                    // create new range
                    aTextRange = basegfx::B2DRange(
                        aTextRange.getMinX() + aTranslation.getX(), aTextRange.getMinY() + aTranslation.getY(),
                        aTextRange.getMaxX() + aTranslation.getX(), aTextRange.getMaxY() + aTranslation.getY());
                }

                // NbcMirror() of SdrTextObj (from which SdrObjCustomShape is derived), adds a
                // 180deg rotation around the shape center to GeoStat.nRotationAngle. So remove here the
                // 180° rotation, which was added by GetTextBounds().
                if(GetCustomShapeObj().IsMirroredY())
                {
                    basegfx::B2DHomMatrix aRotMatrix(basegfx::utils::createRotateAroundPoint(
                        aObjectRange.getCenterX(), aObjectRange.getCenterY(), M_PI));
                    aTextRange.transform(aRotMatrix);
                }
            }

            return aTextRange;
        }

        void ViewContactOfSdrObjCustomShape::createViewIndependentPrimitive2DSequence(drawinglayer::primitive2d::Primitive2DDecompositionVisitor& rVisitor) const
        {
            const SfxItemSet& rItemSet = GetCustomShapeObj().GetMergedItemSet();

            // #i98072# Get shadow and text; eventually suppress the text if it's
            // a TextPath FontworkGallery object
            const drawinglayer::attribute::SdrEffectsTextAttribute aAttribute(
                drawinglayer::primitive2d::createNewSdrEffectsTextAttribute(
                    rItemSet,
                    GetCustomShapeObj().getText(0),
                    GetCustomShapeObj().IsTextPath()));
            drawinglayer::primitive2d::Primitive2DContainer xGroup;
            bool bHasText(!aAttribute.getText().isDefault());

            // create Primitive2DContainer from sub-geometry
            const SdrObject* pSdrObjRepresentation = GetCustomShapeObj().GetSdrObjectFromCustomShape();
            bool b3DShape(false);

            if(pSdrObjRepresentation)
            {
                // tdf#118498 The processing of SdrObjListIter for SdrIterMode::DeepNoGroups
                // did change for 3D-Objects, it now correctly enters and iterates the
                // SdrObjects in the E3dScene (same as for SdrObjGroup). This is more correct
                // as the old version which just checked for dynamic_cast<const SdrObjGroup*>
                // and *only* entered these, ignoring E3dScene as grouping-object.
                // But how to fix that? Taking back the SdrObjListIter change would be easy, but
                // not correct. After checking ViewContactOfE3dScene and ViewContactOfGroup
                // I see that both traverse their children by themselves (on VC-Level,
                // see createViewIndependentPrimitive2DSequence implementations and usage of
                // GetObjectCount()). Thus in principle iterating here (esp. 'deep') seems to
                // be wrong anyways, it might have even created wrong and double geometries
                // (only with complex CustomShapes with multiple representation SdrObjects and
                // only visible when transparency involved, but runtime-expensive).
                // Thus: Just do not iterate, will check behaviour deeply.
                b3DShape = (nullptr != DynCastE3dObject(pSdrObjRepresentation));
                pSdrObjRepresentation->GetViewContact().getViewIndependentPrimitive2DContainer(xGroup);
            }

            if(bHasText || !xGroup.empty())
            {
                // prepare text box geometry
                basegfx::B2DHomMatrix aTextBoxMatrix;
                bool bWordWrap(false);

                // take unrotated snap rect as default, then get the
                // unrotated text box. Rotation needs to be done centered
                const tools::Rectangle aObjectBound(GetCustomShapeObj().GetGeoRect());
                const basegfx::B2DRange aObjectRange = vcl::unotools::b2DRectangleFromRectangle(aObjectBound);

                if(bHasText)
                {
                    // #i101684# get the text range unrotated and absolute to the object range
                    const basegfx::B2DRange aTextRange(getCorrectedTextBoundRect());

                    // Rotation before scaling
                    if(!basegfx::fTools::equalZero(GetCustomShapeObj().GetExtraTextRotation(true)))
                    {
                        basegfx::B2DVector aTranslation(0.5, 0.5);
                        aTextBoxMatrix.translate( -aTranslation.getX(), -aTranslation.getY() );
                        aTextBoxMatrix.rotate(basegfx::deg2rad(
                            360.0 - GetCustomShapeObj().GetExtraTextRotation(true)));
                        aTextBoxMatrix.translate( aTranslation.getX(), aTranslation.getY() );
                    }
                    // give text object a size
                    aTextBoxMatrix.scale(aTextRange.getWidth(), aTextRange.getHeight());

                    // check if we have a rotation/shear at all to take care of
                    const double fExtraTextRotation(GetCustomShapeObj().GetExtraTextRotation());
                    const GeoStat& rGeoStat(GetCustomShapeObj().GetGeoStat());

                    if(rGeoStat.m_nShearAngle || rGeoStat.m_nRotationAngle || !basegfx::fTools::equalZero(fExtraTextRotation))
                    {
                        if(aObjectRange != aTextRange)
                        {
                            // move relative to unrotated object range
                            aTextBoxMatrix.translate(
                                aTextRange.getMinX() - aObjectRange.getMinimum().getX(),
                                aTextRange.getMinY() - aObjectRange.getMinimum().getY());
                        }

                        if(!basegfx::fTools::equalZero(fExtraTextRotation))
                        {
                            basegfx::B2DVector aTranslation(
                                ( aTextRange.getWidth() / 2 ) + ( aTextRange.getMinX() - aObjectRange.getMinimum().getX() ),
                                ( aTextRange.getHeight() / 2 ) + ( aTextRange.getMinY() - aObjectRange.getMinimum().getY() ) );
                            aTextBoxMatrix.translate( -aTranslation.getX(), -aTranslation.getY() );
                            aTextBoxMatrix.rotate(basegfx::deg2rad(360.0 - fExtraTextRotation));
                            aTextBoxMatrix.translate( aTranslation.getX(), aTranslation.getY() );
                        }

                        if(rGeoStat.m_nShearAngle)
                        {
                            aTextBoxMatrix.shearX(-rGeoStat.mfTanShearAngle);
                        }

                        if(rGeoStat.m_nRotationAngle)
                        {
                            aTextBoxMatrix.rotate(toRadians(36000_deg100 - rGeoStat.m_nRotationAngle));
                        }

                        // give text it's target position
                        aTextBoxMatrix.translate(aObjectRange.getMinimum().getX(), aObjectRange.getMinimum().getY());
                    }
                    else
                    {
                        aTextBoxMatrix.translate(aTextRange.getMinX(), aTextRange.getMinY());
                    }

                    // check if SdrTextWordWrapItem is set
                    bWordWrap = GetCustomShapeObj().GetMergedItem(SDRATTR_TEXT_WORDWRAP).GetValue();
                }

                // fill object matrix
                const basegfx::B2DHomMatrix aObjectMatrix(basegfx::utils::createScaleShearXRotateTranslateB2DHomMatrix(
                    aObjectRange.getWidth(), aObjectRange.getHeight(),
                    /*fShearX=*/0, /*fRotate=*/0,
                    aObjectRange.getMinX(), aObjectRange.getMinY()));

                // LOWA: text soft edge from the grab bag (LowaTextSoftEdge): the shape is made
                // without its text and the text is added with a SoftEdgePrimitive2D
                sal_Int32 nTextSoftEdgeEmu(0);
                if (bHasText)
                {
                    css::uno::Any aGrabBag;
                    GetCustomShapeObj().GetGrabBagItem(aGrabBag);
                    css::uno::Sequence<css::beans::PropertyValue> aProps;
                    if (aGrabBag >>= aProps)
                        for (const auto& rProp : aProps)
                            if (rProp.Name == "LowaTextSoftEdge")
                                rProp.Value >>= nTextSoftEdgeEmu;
                }
                // LOWA: with a text glow or shadow, the shape is made without its text too: the
                // glow and shadow go over the fill, then the text over them (drawn once)
                bool bTextOverFx(false);
                if (bHasText)
                {
                    css::uno::Any aGrabBag;
                    GetCustomShapeObj().GetGrabBagItem(aGrabBag);
                    css::uno::Sequence<css::beans::PropertyValue> aProps;
                    if (aGrabBag >>= aProps)
                        for (const auto& rProp : aProps)
                            if (rProp.Name == "LowaTextGlow" || rProp.Name == "LowaTextShadow")
                                bTextOverFx = true;
                }
                const drawinglayer::attribute::SdrEffectsTextAttribute aShapeAttribute(
                    nTextSoftEdgeEmu > 0 || bTextOverFx
                        ? drawinglayer::attribute::SdrEffectsTextAttribute(
                              aAttribute.getShadow(), drawinglayer::attribute::SdrTextAttribute(),
                              aAttribute.getGlow(), aAttribute.getSoftEdgeRadius())
                        : aAttribute);

                // create primitive
                const drawinglayer::primitive2d::Primitive2DReference xReference(
                    new drawinglayer::primitive2d::SdrCustomShapePrimitive2D(
                        aShapeAttribute,
                        std::move(xGroup),
                        aTextBoxMatrix,
                        bWordWrap,
                        b3DShape,
                        aObjectMatrix));
                // LOWA: PowerPoint spreads the glow and the shadow blur of text less on smaller
                // text; GlowPrimitive2D and ShadowPrimitive2D match it at about 120pt
                // (nFontHeight: 1/100 pt, 0 = the shape's text size; EXP-fx15)
                auto lclTextFxScale = [this](sal_Int32 nFontHeight, double fExp) {
                    double fPt(nFontHeight / 100.0);
                    if (fPt <= 0.0)
                    {
                        const sal_uInt32 nHeight(GetCustomShapeObj().GetMergedItem(EE_CHAR_FONTHEIGHT).GetHeight());
                        fPt = GetCustomShapeObj().getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                                  ? nHeight / 20.0 : nHeight * 72.0 / 2540.0;
                    }
                    return fPt > 0.0 ? std::min(1.0, std::pow(fPt / 120.0, fExp)) : 1.0;
                };
                // LOWA: text glow from the grab bag (LowaTextGlow): the text alone, glowing,
                // drawn before the shape so the glow shows around the letters
                drawinglayer::primitive2d::Primitive2DContainer aWithTextGlow{ xReference };
                if (bHasText)
                {
                    css::uno::Any aGrabBag;
                    GetCustomShapeObj().GetGrabBagItem(aGrabBag);
                    css::uno::Sequence<css::beans::PropertyValue> aProps;
                    css::uno::Sequence<css::beans::PropertyValue> aGlow;
                    if (aGrabBag >>= aProps)
                        for (const auto& rProp : aProps)
                            if (rProp.Name == "LowaTextGlow")
                                rProp.Value >>= aGlow;
                    sal_Int32 nRadiusEmu(0), nColor(0), nTransparency(0), nGlowFontHeight(0);
                    for (const auto& rProp : aGlow)
                    {
                        if (rProp.Name == "FontHeight") rProp.Value >>= nGlowFontHeight;
                        else if (rProp.Name == "RadiusEmu") rProp.Value >>= nRadiusEmu;
                        else if (rProp.Name == "Color") rProp.Value >>= nColor;
                        else if (rProp.Name == "Transparency") rProp.Value >>= nTransparency;
                    }
                    if (nRadiusEmu > 0)
                    {
                        const double fRadius(nRadiusEmu * 1.15 * lclTextFxScale(nGlowFontHeight, 0.65)
                            / (GetCustomShapeObj().getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                                   ? 635.0 : 360.0));
                        ::Color aGlowColor(ColorTransparency, nColor);
                        aGlowColor.SetAlpha(255 - std::round(std::clamp(nTransparency, sal_Int32(0), sal_Int32(100)) / 100.0 * 255.0));
                        drawinglayer::primitive2d::Primitive2DContainer aText{
                            drawinglayer::primitive2d::createTextPrimitive(
                                basegfx::B2DPolyPolygon(basegfx::utils::createUnitPolygon()),
                                aTextBoxMatrix, aAttribute.getText(),
                                drawinglayer::attribute::SdrLineAttribute(), false, bWordWrap) };
                        aWithTextGlow = drawinglayer::primitive2d::Primitive2DContainer{
                            xReference,
                            drawinglayer::primitive2d::Primitive2DReference(
                                new drawinglayer::primitive2d::GlowPrimitive2D(
                                    aGlowColor, fRadius, std::move(aText))) };
                    }
                }

                // LOWA: text shadow from the grab bag (LowaTextShadow): the text alone, moved,
                // blurred and colored, drawn before the shape
                if (bHasText)
                {
                    css::uno::Any aGrabBag;
                    GetCustomShapeObj().GetGrabBagItem(aGrabBag);
                    css::uno::Sequence<css::beans::PropertyValue> aProps;
                    css::uno::Sequence<css::beans::PropertyValue> aShadow;
                    if (aGrabBag >>= aProps)
                        for (const auto& rProp : aProps)
                            if (rProp.Name == "LowaTextShadow")
                                rProp.Value >>= aShadow;
                    if (aShadow.hasElements())
                    {
                        sal_Int32 nBlurEmu(0), nDistEmu(0), nDir(0), nColor(0), nTransparency(0), nShadowFontHeight(0);
                        for (const auto& rProp : aShadow)
                        {
                            if (rProp.Name == "FontHeight") rProp.Value >>= nShadowFontHeight;
                            else if (rProp.Name == "BlurEmu") rProp.Value >>= nBlurEmu;
                            else if (rProp.Name == "DistEmu") rProp.Value >>= nDistEmu;
                            else if (rProp.Name == "Dir") rProp.Value >>= nDir;
                            else if (rProp.Name == "Color") rProp.Value >>= nColor;
                            else if (rProp.Name == "Transparency") rProp.Value >>= nTransparency;
                        }
                        const double fEmuToModel(
                            GetCustomShapeObj().getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                                ? 1.0 / 635.0 : 1.0 / 360.0);
                        const double fDirRad(basegfx::deg2rad(nDir / 60000.0));
                        drawinglayer::primitive2d::Primitive2DContainer aText{
                            drawinglayer::primitive2d::createTextPrimitive(
                                basegfx::B2DPolyPolygon(basegfx::utils::createUnitPolygon()),
                                aTextBoxMatrix, aAttribute.getText(),
                                drawinglayer::attribute::SdrLineAttribute(), false, bWordWrap) };
                        drawinglayer::primitive2d::Primitive2DContainer aTextShadow{
                            drawinglayer::primitive2d::Primitive2DReference(
                                new drawinglayer::primitive2d::ShadowPrimitive2D(
                                    basegfx::utils::createTranslateB2DHomMatrix(
                                        nDistEmu * fEmuToModel * cos(fDirRad),
                                        nDistEmu * fEmuToModel * sin(fDirRad)),
                                    ::Color(ColorTransparency, nColor).getBColor(),
                                    // 0.75: the blur as PowerPoint draws it (EXP-fx15)
                                    nBlurEmu * fEmuToModel * 0.85 * lclTextFxScale(nShadowFontHeight, 0.5),
                                    std::move(aText))) };
                        if (nTransparency > 0)
                            aTextShadow = drawinglayer::primitive2d::Primitive2DContainer{
                                drawinglayer::primitive2d::Primitive2DReference(
                                    new drawinglayer::primitive2d::UnifiedTransparencePrimitive2D(
                                        std::move(aTextShadow), std::min(nTransparency, sal_Int32(100)) / 100.0)) };
                        aWithTextGlow.insert(aWithTextGlow.begin() + 1, aTextShadow.begin(), aTextShadow.end());
                    }
                }
                if (bTextOverFx && nTextSoftEdgeEmu <= 0)
                    aWithTextGlow.push_back(drawinglayer::primitive2d::createTextPrimitive(
                        basegfx::B2DPolyPolygon(basegfx::utils::createUnitPolygon()),
                        aTextBoxMatrix, aAttribute.getText(),
                        drawinglayer::attribute::SdrLineAttribute(), false, bWordWrap));

                // LOWA: text reflection from the grab bag (LowaTextReflection): the text alone,
                // mirrored around its own (ink) range, faded like a shape reflection
                if (bHasText)
                {
                    css::uno::Any aGrabBag;
                    GetCustomShapeObj().GetGrabBagItem(aGrabBag);
                    css::uno::Sequence<css::beans::PropertyValue> aProps;
                    css::uno::Sequence<css::beans::PropertyValue> aReflection;
                    bool bFound(false);
                    if (aGrabBag >>= aProps)
                        for (const auto& rProp : aProps)
                            if (rProp.Name == "LowaTextReflection")
                                bFound = (rProp.Value >>= aReflection);
                    if (bFound)
                    {
                        drawinglayer::primitive2d::Primitive2DContainer aText{
                            drawinglayer::primitive2d::createTextPrimitive(
                                basegfx::B2DPolyPolygon(basegfx::utils::createUnitPolygon()),
                                aTextBoxMatrix, aAttribute.getText(),
                                drawinglayer::attribute::SdrLineAttribute(), false, bWordWrap) };
                        const basegfx::B2DRange aTextRange(
                            aText.getB2DRange(drawinglayer::geometry::ViewInformation2D()));
                        aWithTextGlow.append(drawinglayer::primitive2d::createReflectionFromAttribs(
                            aText, aReflection, aTextRange,
                            GetCustomShapeObj().getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                                ? 1.0 / 635.0 : 1.0 / 360.0));
                    }
                }

                // LOWA: text inner shadow from the grab bag (LowaTextInnerShadow), built with
                // transparence masks since the letters' outlines are not at hand here
                if (bHasText)
                {
                    css::uno::Any aGrabBag;
                    GetCustomShapeObj().GetGrabBagItem(aGrabBag);
                    css::uno::Sequence<css::beans::PropertyValue> aProps;
                    css::uno::Sequence<css::beans::PropertyValue> aInner;
                    if (aGrabBag >>= aProps)
                        for (const auto& rProp : aProps)
                            if (rProp.Name == "LowaTextInnerShadow")
                                rProp.Value >>= aInner;
                    if (aInner.hasElements())
                    {
                        sal_Int32 nBlurEmu(0), nDistEmu(0), nDir(0), nColor(0), nTransparency(0);
                        for (const auto& rProp : aInner)
                        {
                            if (rProp.Name == "BlurEmu") rProp.Value >>= nBlurEmu;
                            else if (rProp.Name == "DistEmu") rProp.Value >>= nDistEmu;
                            else if (rProp.Name == "Dir") rProp.Value >>= nDir;
                            else if (rProp.Name == "Color") rProp.Value >>= nColor;
                            else if (rProp.Name == "Transparency") rProp.Value >>= nTransparency;
                        }
                        const double fEmuToModel(
                            GetCustomShapeObj().getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                                ? 1.0 / 635.0 : 1.0 / 360.0);
                        const double fBlur(nBlurEmu * fEmuToModel);
                        const double fDist(nDistEmu * fEmuToModel);
                        const double fDirRad(basegfx::deg2rad(nDir / 60000.0));
                        drawinglayer::primitive2d::Primitive2DContainer aText{
                            drawinglayer::primitive2d::createTextPrimitive(
                                basegfx::B2DPolyPolygon(basegfx::utils::createUnitPolygon()),
                                aTextBoxMatrix, aAttribute.getText(),
                                drawinglayer::attribute::SdrLineAttribute(), false, bWordWrap) };
                        basegfx::B2DRange aRange(aText.getB2DRange(drawinglayer::geometry::ViewInformation2D()));
                        aRange.grow(fDist + 2.0 * fBlur + 1.0);
                        const basegfx::B2DPolyPolygon aRect(basegfx::utils::createPolygonFromRect(aRange));
                        const basegfx::BColor aBlack(0.0, 0.0, 0.0), aWhite(1.0, 1.0, 1.0);
                        using namespace drawinglayer::primitive2d;
                        // mask 1: transparent where the letters, moved against the shadow, still are
                        Primitive2DContainer aMask1{
                            Primitive2DReference(new PolyPolygonColorPrimitive2D(aRect, aBlack)),
                            Primitive2DReference(new ShadowPrimitive2D(
                                basegfx::utils::createTranslateB2DHomMatrix(-fDist * cos(fDirRad), -fDist * sin(fDirRad)),
                                aWhite, fBlur, Primitive2DContainer(aText))) };
                        Primitive2DContainer aShadow{ Primitive2DReference(new TransparencePrimitive2D(
                            Primitive2DContainer{ Primitive2DReference(new PolyPolygonColorPrimitive2D(
                                aRect, ::Color(ColorTransparency, nColor).getBColor())) },
                            std::move(aMask1))) };
                        // mask 2: transparent outside the letters
                        Primitive2DContainer aMask2{
                            Primitive2DReference(new PolyPolygonColorPrimitive2D(aRect, aWhite)),
                            Primitive2DReference(new ShadowPrimitive2D(
                                basegfx::B2DHomMatrix(), aBlack, 0.0, std::move(aText))) };
                        Primitive2DContainer aInnerShadow{ Primitive2DReference(
                            new TransparencePrimitive2D(std::move(aShadow), std::move(aMask2))) };
                        if (nTransparency > 0)
                            aInnerShadow = Primitive2DContainer{ Primitive2DReference(
                                new UnifiedTransparencePrimitive2D(
                                    std::move(aInnerShadow), std::min(nTransparency, sal_Int32(100)) / 100.0)) };
                        aWithTextGlow.append(std::move(aInnerShadow));
                    }
                }

                if (nTextSoftEdgeEmu > 0)
                {
                    // 0.4 of the radius: LibreOffice's soft edge erodes by the whole radius, which
                    // removes the strokes of letters; Office keeps thin, faded strokes
                    const double fRadius(nTextSoftEdgeEmu * 0.4
                        / (GetCustomShapeObj().getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip
                               ? 635.0 : 360.0));
                    drawinglayer::primitive2d::Primitive2DContainer aText{
                        drawinglayer::primitive2d::createTextPrimitive(
                            basegfx::B2DPolyPolygon(basegfx::utils::createUnitPolygon()),
                            aTextBoxMatrix, aAttribute.getText(),
                            drawinglayer::attribute::SdrLineAttribute(), false, bWordWrap) };
                    aWithTextGlow.push_back(drawinglayer::primitive2d::Primitive2DReference(
                        new drawinglayer::primitive2d::SoftEdgePrimitive2D(fRadius, std::move(aText))));
                }

                // LOWA: DrawingML inner shadow and reflection
                rVisitor.visit(drawinglayer::primitive2d::createEmbeddedDrawingMLEffectsPrimitive(
                    std::move(aWithTextGlow),
                    GetCustomShapeObj(),
                    vcl::unotools::b2DRectangleFromRectangle(GetCustomShapeObj().GetSnapRect())));
            }
        }

} // end of namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
