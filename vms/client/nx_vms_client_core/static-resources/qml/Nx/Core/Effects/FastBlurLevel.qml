// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

// One level of FastBlur: the previous level, blurred a little, at half its size.
Item
{
    property Item previous: null //< A texture provider.

    readonly property alias texture: levelTexture

    visible: false

    ShaderEffect
    {
        id: downsample

        readonly property Item source: previous
        readonly property real xStep: 1 / width
        readonly property real yStep: 1 / height

        width: levelTexture.width
        height: levelTexture.height
        smooth: true

        vertexShader: "qrc:/qml/Nx/Core/Effects/FastBlurLevel.vert.qsb"
        fragmentShader: "qrc:/qml/Nx/Core/Effects/FastBlurLevel.frag.qsb"
    }

    ShaderEffectSource
    {
        id: levelTexture

        width: previous ? previous.width / 2 : 0
        height: previous ? previous.height / 2 : 0
        sourceItem: downsample
        smooth: true
    }
}
