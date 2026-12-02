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

#pragma once

#include <basegfx/matrix/b2dhommatrix.hxx>
#include <drawinglayer/attribute/sdrglowattribute.hxx>
#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>

#include <svx/svxdllapi.h>

// predefines
#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/uno/Sequence.hxx>

class SdrObject;

namespace basegfx {
    class B2DPolygon;
    class B2DPolyPolygon;
    class B2DHomMatrix;
}

namespace drawinglayer::attribute {
    class SdrFillAttribute;
    class SdrLineAttribute;
    class FillGradientAttribute;
    class SdrShadowAttribute;
    class SdrLineStartEndAttribute;
    class SdrTextAttribute;
}


namespace drawinglayer::primitive2d
    {
        Primitive2DReference SVXCORE_DLLPUBLIC createPolyPolygonFillPrimitive(
            const basegfx::B2DPolyPolygon& rPolyPolygon,
            const attribute::SdrFillAttribute& rFill,
            const attribute::FillGradientAttribute& rFillGradient);

        Primitive2DReference SVXCORE_DLLPUBLIC createPolyPolygonFillPrimitive(
            const basegfx::B2DPolyPolygon& rPolyPolygon,
            const basegfx::B2DRange& rDefinitionRange,
            const attribute::SdrFillAttribute& rFill,
            const attribute::FillGradientAttribute& rFillGradient);

        Primitive2DReference SVXCORE_DLLPUBLIC createPolygonLinePrimitive(
            const basegfx::B2DPolygon& rPolygon,
            const attribute::SdrLineAttribute& rLine,
            const attribute::SdrLineStartEndAttribute& rStroke);

        Primitive2DReference SVXCORE_DLLPUBLIC createTextPrimitive(
            const basegfx::B2DPolyPolygon& rUnitPolyPolygon,
            const basegfx::B2DHomMatrix& rObjectTransform,
            const attribute::SdrTextAttribute& rText,
            const attribute::SdrLineAttribute& rStroke,
            bool bCellText,
            bool bWordWrap);

        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedShadowPrimitive(
            Primitive2DContainer&& rContent,
            const attribute::SdrShadowAttribute& rShadow,
            const basegfx::B2DHomMatrix& rObjectMatrix = basegfx::B2DHomMatrix(),
            const Primitive2DContainer* pContentForShadow = nullptr);

        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedGlowPrimitive(
            Primitive2DContainer&& rContent,
            const attribute::SdrGlowAttribute& rGlow);

        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedSoftEdgePrimitive(
            Primitive2DContainer&& aContent,
            sal_Int32 nRadius);

        // LOWA: add the DrawingML reflection (a:reflection) kept in the object's
        // InteropGrabBag ("EffectProperties"), if any. rObjectRange is the object's
        // snap range in model units.
        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedReflectionPrimitive(
            Primitive2DContainer&& rContent,
            const SdrObject& rObject,
            const basegfx::B2DRange& rObjectRange);

        // LOWA: add the DrawingML inner shadow (a:innerShdw) kept in the grab bag, if any
        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedInnerShadowPrimitive(
            Primitive2DContainer&& rContent,
            const SdrObject& rObject);

        // LOWA: the gradient / compound line kept in the grab bag ("LowaLineFx"), if any
        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedLineFxPrimitive(
            Primitive2DContainer&& rContent,
            const SdrObject& rObject,
            const basegfx::B2DRange& rObjectRange);

        // LOWA: the skewed outer shadow (outerShdw with kx/ky), if the grab bag flags one
        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedSkewShadowPrimitive(
            Primitive2DContainer&& rContent,
            const SdrObject& rObject,
            const basegfx::B2DRange& rObjectRange);

        // LOWA: only the reflection of rContent (not rContent itself), from the attributes of a
        // DrawingML reflection, mirrored around rRange (in model units)
        Primitive2DContainer SVXCORE_DLLPUBLIC createReflectionFromAttribs(
            const Primitive2DContainer& rContent,
            const css::uno::Sequence<css::beans::PropertyValue>& rAttribs,
            const basegfx::B2DRange& rRange,
            double fEmuToModel);

        // LOWA: inner shadow, then reflection
        Primitive2DContainer SVXCORE_DLLPUBLIC createEmbeddedDrawingMLEffectsPrimitive(
            Primitive2DContainer&& rContent,
            const SdrObject& rObject,
            const basegfx::B2DRange& rObjectRange);

} // end of namespace drawinglayer::primitive2d


/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
