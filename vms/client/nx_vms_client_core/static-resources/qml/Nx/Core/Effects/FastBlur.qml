// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

/**
 * Blurs the source in place as Qt5Compat's FastBlur did without a transparent border: a mix of
 * ever smaller copies of the source, chosen by the radius. MultiEffect's blur looks different.
 */
Item
{
    id: fastBlur

    property Item source: null
    property real radius: 0

    ShaderEffectSource
    {
        id: fullSize

        width: Math.ceil(fastBlur.width / 32) * 32
        height: Math.ceil(fastBlur.height / 32) * 32
        sourceItem: fastBlur.source
        smooth: fastBlur.radius > 0
        visible: false
    }

    FastBlurLevel { id: half; previous: fullSize }
    FastBlurLevel { id: quarter; previous: half.texture }
    FastBlurLevel { id: eighth; previous: quarter.texture }
    FastBlurLevel { id: sixteenth; previous: eighth.texture }
    FastBlurLevel { id: thirtySecond; previous: sixteenth.texture }

    ShaderEffect
    {
        readonly property Item level1: fullSize
        readonly property Item level2: half.texture
        readonly property Item level3: quarter.texture
        readonly property Item level4: eighth.texture
        readonly property Item level5: sixteenth.texture
        readonly property Item level6: thirtySecond.texture

        // Level n weighs most where lod is its center, 0.1 + 0.2 (n - 1), and fades linearly to
        // nothing 0.5 away; the weights are then scaled to sum to 1.
        readonly property real lod: Math.sqrt(fastBlur.radius / 64) * 1.2 - 0.2
        readonly property var weights:
        {
            const raw = [0.1, 0.3, 0.5, 0.7, 0.9, 1.1].map(
                center => Math.max(0, 1 - 2 * Math.abs(lod - center)))
            const sum = raw.reduce((a, b) => a + b, 0)
            return raw.map(weight => weight / sum)
        }
        readonly property real weight1: weights[0]
        readonly property real weight2: weights[1]
        readonly property real weight3: weights[2]
        readonly property real weight4: weights[3]
        readonly property real weight5: weights[4]
        readonly property real weight6: weights[5]

        anchors.fill: parent
        visible: !!fastBlur.source

        fragmentShader: "qrc:/qml/Nx/Core/Effects/FastBlur.frag.qsb"
    }
}
