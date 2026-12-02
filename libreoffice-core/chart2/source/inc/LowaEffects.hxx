/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
#pragma once

// LOWA: DrawingML effects of chart objects.
//
// chart2 has no shadow, glow, soft edge or line end (arrow) settings, and LibreOffice draws
// neither gradient nor compound (double, triple) lines. The OOXML chart import
// (oox/source/drawingml/chart/objectformatter.cxx) puts what Office draws into one property,
// "LowaEffects": a sequence of drawing shape properties (Shadow, ShadowXDistance, ...,
// GlowEffectRadius, SoftEdgeRadius, LineStart, LineEnd, ..., and an InteropGrabBag holding
// "LowaChartLineFx" for gradient / compound lines). The chart view sets them on the shapes it creates
// for data series, data points, the wall and the page background (applyLowaEffects in
// PropertyMapper); svx draws them.
// Only data points / series (DataPointProperties), Wall and PageBackground have the property, and
// Axis, where it holds "LowaBaseFontHeight" (double, points): the base font size of the chart, which
// the view uses to space the automatic major ticks (VCartesianAxis::estimateMaximumAutoMainIncrementCount;
// set by oox AxisConverter from ObjectFormatter::getLowaBaseFontHeight).

#include "FastPropertyIdRanges.hxx"

#include <com/sun/star/beans/Property.hpp>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/uno/Sequence.hxx>
#include <cppu/unotype.hxx>
#include <rtl/ustring.hxx>

#include <vector>

namespace chart::LowaEffects
{
inline constexpr OUString PROPERTY_NAME = u"LowaEffects"_ustr;
inline constexpr sal_Int32 PROP_LOWA_EFFECTS = FAST_PROPERTY_ID_START + 19000;

inline void AddPropertiesToVector(std::vector<css::beans::Property>& rOutProperties)
{
    rOutProperties.emplace_back(
        PROPERTY_NAME, PROP_LOWA_EFFECTS,
        cppu::UnoType<css::uno::Sequence<css::beans::PropertyValue>>::get(),
        css::beans::PropertyAttribute::BOUND | css::beans::PropertyAttribute::MAYBEVOID
            | css::beans::PropertyAttribute::MAYBEDEFAULT);
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
