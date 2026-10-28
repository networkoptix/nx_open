// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick

// One direction of DropShadow's blur.
ShaderEffect
{
    property Item source: null
    property vector2d tapStep
    property real deviation: 1
    property int kernelRadius: 4
    property int shadowMode: 0
    property color color: "black"
    property real thickness: 1

    fragmentShader: "qrc:/qml/Nx/Core/Effects/GaussianBlur.frag.qsb"
}
