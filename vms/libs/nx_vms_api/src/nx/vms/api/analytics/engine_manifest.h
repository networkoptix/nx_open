// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QList>

#include <nx/fusion/model_functions_fwd.h>
#include <nx/reflect/enum_instrument.h>
#include <nx/reflect/instrument.h>
#include <nx/utils/json/qjson.h>
#include <nx/utils/uuid.h>
#include <nx/vms/api/analytics/integration_action.h>
#include <nx/vms/api/analytics/manifest_error.h>
#include <nx/vms/api/analytics/manifest_items.h>
#include <nx/vms/api/analytics/object_action.h>
#include <nx/vms/api/analytics/stream_type.h>
#include <nx/vms/api/analytics/type_library.h>
#include <nx/vms/api/types/motion_types.h>

namespace nx::vms::api::analytics {

NX_REFLECTION_ENUM_CLASS(EngineCapability,
    noCapabilities = 0,
    needUncompressedVideoFrames_yuv420 = 1 << 0,
    needUncompressedVideoFrames_argb = 1 << 1,
    needUncompressedVideoFrames_abgr = 1 << 2,
    needUncompressedVideoFrames_rgba = 1 << 3,
    needUncompressedVideoFrames_bgra = 1 << 4,
    needUncompressedVideoFrames_rgb = 1 << 5,
    needUncompressedVideoFrames_bgr = 1 << 6,
    deviceDependent = 1 << 7,
    keepObjectBoundingBoxRotation = 1 << 8,
    noAutoBestShots = 1 << 9,
    updateMotionSensitivity = 1 << 10
)
Q_DECLARE_FLAGS(EngineCapabilities, EngineCapability)

/**%apidoc
 * The data structure that is given by each Analytics Integration's Engine to the Server after the
 * Engine has been created by the Integration.
 * <br/>
 * See the description of the fields in `src/nx/sdk/analytics/manifests.md` in the SDK.
 */
struct NX_VMS_API EngineManifest
{
    /**%apidoc[opt] */
    EngineCapabilities capabilities;

    /**%apidoc[opt] */
    StreamTypes streamTypeFilter;

    /**%apidoc[opt] */
    StreamIndex preferredStream = StreamIndex::undefined;

    /**%apidoc[opt]
     * %deprecated Use "typeLibrary" section instead.
     */
    std::vector<AnalyticsEventType> eventTypes;

    /**%apidoc[opt]
     * %deprecated Use "typeLibrary" section instead.
     */
    std::vector<ObjectType> objectTypes;

    /**%apidoc[opt]
     * %deprecated Use "typeLibrary" section instead.
     */
    std::vector<Group> groups;

    /**%apidoc[opt] */
    std::vector<ObjectAction> objectActions;

    /**%apidoc[opt] */
    std::vector<IntegrationAction> integrationActions;


    /**%apidoc[opt] */
    QJsonObject deviceAgentSettingsModel;

    /**%apidoc[opt] */
    TypeLibrary typeLibrary;

    /**%apidoc[opt]
     * Plugin could provide vector attached to a best shot.
     * At this case plugin should provide vectorization model name.
     * List of supported vectorization models can be read via UtilityProvider.
     * The vector is pooled with the other vectors of the Track. With a Vectorizer module loaded,
     * a vector of another model is ignored, and the module vectorizes the Best Shot frame.
     */
    std::string vectorizationModel;

    bool operator==(const EngineManifest& other) const = default;
};
#define EngineManifest_Fields \
    (capabilities) \
    (streamTypeFilter) \
    (preferredStream) \
    (eventTypes) \
    (objectTypes) \
    (objectActions) \
    (integrationActions) \
    (deviceAgentSettingsModel) \
    (groups) \
    (typeLibrary) \
    (vectorizationModel)

QN_FUSION_DECLARE_FUNCTIONS(EngineManifest, (json), NX_VMS_API)
Q_DECLARE_OPERATORS_FOR_FLAGS(EngineCapabilities)

NX_REFLECTION_INSTRUMENT(EngineManifest, EngineManifest_Fields);

NX_VMS_API std::vector<ManifestError> validate(const EngineManifest& manifest);
NX_VMS_API bool isPixelFormatSpecified(const EngineManifest& manifest);

} // namespace nx::vms::api::analytics
