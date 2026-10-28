// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Window

/**
 * Draws the source with a soft shadow behind it, as Qt5Compat's DropShadow did at its default 9
 * samples and transparent border: the properties mean what they meant there. MultiEffect's shadow
 * looks different at any setting.
 */
Item
{
    id: dropShadow

    property Item source: null
    property real radius: 4
    property color color: "black"
    property real horizontalOffset: 0
    property real verticalOffset: 0
    property real spread: 0

    // The source with transparent side margins for the horizontal blur to spread into.
    ShaderEffectSource
    {
        id: sourceTexture

        sourceItem: dropShadow.source
        sourceRect: Qt.rect(-d.padding, 0, d.paddedWidth, dropShadow.height)
        smooth: true
        visible: false
    }

    GaussianBlurPass
    {
        id: horizontalPass

        width: d.paddedWidth
        height: dropShadow.height

        source: sourceTexture
        tapStep: Qt.vector2d(d.tapSpacing / (d.paddedWidth * d.dpr), 0)
        deviation: d.deviation
        kernelRadius: d.kernelRadius
        shadowMode: 1
        color: "white"
        thickness: d.thickness

        visible: false
        blending: false
        layer.enabled: !!dropShadow.source
        layer.smooth: true
        layer.sourceRect: Qt.rect(0, -d.padding, d.paddedWidth, d.paddedHeight)
    }

    GaussianBlurPass
    {
        x: -d.padding + Math.round(dropShadow.horizontalOffset)
        y: -d.padding + Math.round(dropShadow.verticalOffset)
        width: d.paddedWidth
        height: d.paddedHeight

        source: horizontalPass
        tapStep: Qt.vector2d(0, d.tapSpacing / (d.paddedHeight * d.dpr))
        deviation: d.deviation
        kernelRadius: d.kernelRadius
        shadowMode: 1
        color: dropShadow.color
        thickness: d.thickness

        visible: !!dropShadow.source
    }

    // The source itself, on top.
    ShaderEffect
    {
        readonly property Item source: sourceTexture

        x: -d.padding
        width: d.paddedWidth
        height: dropShadow.height
        visible: !!dropShadow.source
    }

    QtObject
    {
        id: d

        // Qt5Compat scales the radius and the 9 samples to device pixels.
        readonly property real dpr: dropShadow.Screen.devicePixelRatio
        readonly property real blurRadius: dropShadow.radius * dpr
        // Capped at the most taps GaussianBlur.frag takes.
        readonly property int kernelRadius: Math.min(32, Math.trunc(Math.trunc(9 * dpr) / 2))
        readonly property real tapSpacing: kernelRadius > 0 ? blurRadius / kernelRadius : 0
        // Wider than the blur reaches, as in Qt5Compat: a tighter padding moves the texel grid,
        // which shows at fractional pixel ratios.
        readonly property real padding: blurRadius

        // Truncated as Qt5Compat truncates them, which shows at fractional pixel ratios.
        readonly property int paddedWidth: dropShadow.width + 2 * padding
        readonly property int paddedHeight: dropShadow.height + 2 * padding

        // A zero deviation would divide by zero in the shader.
        readonly property real deviation: Math.max(0.00001, (blurRadius + 1) / 3.3333)

        readonly property real thickness:
            Math.max(0, Math.min(0.98, 1 - dropShadow.spread * 0.98))
    }
}
