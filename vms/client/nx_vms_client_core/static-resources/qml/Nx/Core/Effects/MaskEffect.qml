// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Effects

/**
 * Shows the source where the mask item is opaque, as Qt5Compat's OpacityMask did. Partial mask
 * alpha, such as an antialiased edge, passes through a smoothstep, so a translucent mask shows
 * less of the source than OpacityMask did. The mask may be any item, also one outside the scene,
 * such as an inline Rectangle.
 */
MultiEffect
{
    id: maskEffect

    property Item mask: null

    maskEnabled: true

    // MultiEffect's mask is a hard step at alpha 0 by default, which would turn the antialiased
    // edge of a rounded mask into a jagged one. This pair makes it a smoothstep over the whole
    // alpha range instead.
    maskThresholdMin: 0.5
    maskSpreadAtMin: 1.0

    // MultiEffect samples the mask as a texture, which a plain item does not provide.
    maskSource: ShaderEffectSource { sourceItem: maskEffect.mask }
}
