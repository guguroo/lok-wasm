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

#ifndef INCLUDED_OOX_DRAWINGML_TEXTCHARACTERPROPERTIES_HXX
#define INCLUDED_OOX_DRAWINGML_TEXTCHARACTERPROPERTIES_HXX

#include <com/sun/star/uno/Sequence.hxx>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <oox/helper/helper.hxx>
#include <oox/helper/propertymap.hxx>
#include <oox/drawingml/color.hxx>
#include <drawingml/textfont.hxx>

#include <drawingml/fillproperties.hxx>
#include <drawingml/lineproperties.hxx>

namespace oox { class PropertySet; }

namespace oox::drawingml {


struct TextCharacterProperties
{
    PropertyMap         maHyperlinkPropertyMap;
    TextFont            maLatinFont;
    TextFont            maLatinThemeFont;
    TextFont            maAsianFont;
    TextFont            maAsianThemeFont;
    TextFont            maComplexFont;
    TextFont            maComplexThemeFont;
    TextFont            maSymbolFont;
    Color               maUnderlineColor;
    Color               maHighlightColor;
    std::optional< OUString > moLang;
    std::optional< sal_Int32 > moHeight;
    /// If a font scale has to be applied manually to moHeight.
    std::optional< double > moFontScale;
    std::optional< sal_Int32 > moSpacing;
    std::optional< sal_Int32 > moUnderline;
    std::optional< sal_Int32 > moBaseline;
    std::optional< sal_Int32 > moStrikeout;
    std::optional< sal_Int32 > moCaseMap;
    std::optional< bool >    moBold;
    std::optional< bool >    moItalic;
    std::optional< bool >    moUnderlineLineFollowText;
    std::optional< bool >    moUnderlineFillFollowText;
    /// LOWA: 文字の外側の影（a:effectLst の outerShdw・prstShdw）。空の effectLst は「影なし」
    std::optional< bool >    moShadow;
    /// LOWA: 文字の光彩（a:effectLst の a:glow）の半径（EMU）と色
    std::optional< sal_Int32 > moGlowRad;
    Color               maGlowColor;
    /// LOWA: 文字のソフトエッジ（a:effectLst の a:softEdge）の半径（EMU）
    std::optional< sal_Int32 > moSoftEdgeRad;
    /// LOWA: 文字の外側の影（a:outerShdw）のぼかし・距離（EMU）・向き（1/60000 度）と色
    std::optional< sal_Int32 > moShadowBlur;
    std::optional< sal_Int32 > moShadowDist;
    std::optional< sal_Int32 > moShadowDir;
    Color               maShadowColor;
    /// LOWA: 文字の反射（a:effectLst の a:reflection）の属性（名前と値。値は整数か algn の文字列）
    std::optional< css::uno::Sequence< css::beans::PropertyValue > > moReflection;
    /// LOWA: 文字の内側の影（a:innerShdw）のぼかし・距離（EMU）・向き（1/60000 度）と色
    std::optional< sal_Int32 > moInnerShadowBlur;
    std::optional< sal_Int32 > moInnerShadowDist;
    std::optional< sal_Int32 > moInnerShadowDir;
    Color               maInnerShadowColor;
    std::optional<LineProperties> moTextOutlineProperties;

    FillProperties      maFillProperties;
    /// Set if there was a property set that alters run visually during import
    bool mbHasVisualRunProperties;

    std::vector<css::beans::PropertyValue> maTextEffectsProperties;

    /** Overwrites all members that are explicitly set in rSourceProps. */
    void                assignUsed( const TextCharacterProperties& rSourceProps );

    /** Returns the current character size. If possible the masterstyle should
        have been applied before, otherwise the character size can be zero and
        the default value is returned. */
    float               getCharHeightPoints( float fDefault ) const;

    /** Writes the properties to the passed property map. */
    void                pushToPropMap(
                            PropertyMap& rPropMap,
                            const ::oox::core::XmlFilterBase& rFilter ) const;

    /** Writes the properties to the passed property set. */
    void                pushToPropSet(
                            PropertySet& rPropSet,
                            const ::oox::core::XmlFilterBase& rFilter ) const;

    TextCharacterProperties() : mbHasVisualRunProperties(false) {}
};


} // namespace oox::drawingml

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
