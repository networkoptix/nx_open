// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "camera_resource.h"

#include <core/ptz/ptz_constants.h>
#include <core/resource/motion_window.h>
#include <core/resource/resource_type.h>
#include <core/resource_management/resource_pool.h>
#include <core/resource_management/status_dictionary.h>
#include <nx/fusion/model_functions.h>
#include <nx/reflect/json/serializer.h>
#include <nx/streaming/archive_stream_reader.h>
#include <nx/streaming/rtsp_client_archive_delegate.h>
#include <nx/utils/log/assert.h>
#include <nx/vms/api/data/resource_property_key.h>
#include <nx/vms/client/core/access/access_controller.h>
#include <nx/vms/client/core/network/remote_connection.h>
#include <nx/vms/client/core/system_context.h>

namespace nx::vms::client::core {

using namespace nx::vms::api;

namespace {

const QString kAutoSendPtzStopCommandProperty("autoSendPtzStopCommand");

bool cameraExists(QnResourcePool* resourcePool, const nx::Uuid& id)
{
    return resourcePool && resourcePool->getResourceById<QnVirtualCameraResource>(id);
}

} // namespace

CameraResource::CameraResource(const nx::Uuid& resourceTypeId)
{
    setTypeId(resourceTypeId);
    addFlags(Qn::server_live_cam);
}

QString CameraResource::getName() const
{
    return getUserDefinedName();
}

void CameraResource::setName(const QString& name)
{
    {
        NX_MUTEX_LOCKER lock(&m_attributesMutex);
        if (m_userAttributes.cameraName == name)
            return;
        m_userAttributes.cameraName = name;
    }
    emit nameChanged(toSharedPointer(this));
}

Qn::ResourceFlags CameraResource::flags() const
{
    Qn::ResourceFlags result = base_type::flags();
    if (isIOModule())
        result |= Qn::io_module;

    if (!isDtsBased() && (supportedMotionTypes() != MotionTypes{MotionType::none}))
        result |= Qn::motion;

    return result;
}

ResourceStatus CameraResource::getStatus() const
{
    if (auto context = systemContext())
    {
        const auto serverStatus = context->resourceStatusDictionary()->value(getParentId());
        if (serverStatus == ResourceStatus::offline
            || serverStatus == ResourceStatus::unauthorized
            || serverStatus == ResourceStatus::mismatchedCertificate)
        {
            return ResourceStatus::offline;
        }
    }
    return QnResource::getStatus();
}

void CameraResource::setParentId(const nx::Uuid& parent)
{
    nx::Uuid oldValue = getParentId();
    if (oldValue != parent)
    {
        base_type::setParentId(parent);
        if (!oldValue.isNull())
            emit statusChanged(toSharedPointer(this), Qn::StatusChangeReason::Local);
    }
}

bool CameraResource::hasAudio() const
{
    auto context = qobject_cast<SystemContext*>(systemContext());
    if (!NX_ASSERT(context))
        return false;

    // If we don't have PlayAudioPermission for this camera then it effectively doesn't have audio.
    return base_type::hasAudio()
        && context->accessController()->hasPermissions(toSharedPointer(), Qn::PlayAudioPermission);
}

bool CameraResource::isAudioSupported() const
{
    return QnResource::getProperty(nx::vms::api::device_properties::kIsAudioSupported).toInt() > 0
        || base_type::isAudioSupported();
}

QnAbstractStreamDataProvider* CameraResource::createDataProvider(Qn::ConnectionRole role)
{
    NX_ASSERT(role == Qn::CR_Default);
    const bool needRtsp = hasVideo() || hasAudio();
    if (!needRtsp)
        return {};

    const auto camera = toSharedPointer(this);
    const auto result = new QnArchiveStreamReader(camera);
    auto delegate = std::make_unique<QnRtspClientArchiveDelegate>(result, "ClientCamera");

    delegate->setCamera(camera);

    connect(delegate.get(), &QnRtspClientArchiveDelegate::dataDropped,
        this, &CameraResource::dataDropped);

    connect(delegate.get(), &QnRtspClientArchiveDelegate::needUpdateTimeLine,
        this, &CameraResource::footageAdded);

    result->setArchiveDelegate(std::move(delegate));
    result->setRole(role);
    return result;
}

bool CameraResource::isPtzSupported() const
{
    // Camera must have at least one ptz control capability but fisheye must be disabled.
    return hasAnyOfPtzCapabilities(
            Ptz::Capability::continuousPanTiltZoom | Ptz::Capability::viewport)
        && !hasAnyOfPtzCapabilities(Ptz::Capability::virtual_);
}

bool CameraResource::isPtzRedirected() const
{
    return !getProperty(nx::vms::api::device_properties::kPtzTargetId).isEmpty();
}

CameraResourcePtr CameraResource::ptzRedirectedTo() const
{
    const auto redirectId = getProperty(nx::vms::api::device_properties::kPtzTargetId);
    if (redirectId.isEmpty() || !resourcePool())
        return {};

    return resourcePool()->getResourceByPhysicalId<CameraResource>(redirectId);
}

bool CameraResource::autoSendPtzStopCommand() const
{
    return getProperty(kAutoSendPtzStopCommandProperty).isEmpty();
}

void CameraResource::setAutoSendPtzStopCommand(bool value)
{
    setProperty(kAutoSendPtzStopCommandProperty, value ? QString() : QString("0"));
}

void CameraResource::updateInternal(const QnResourcePtr& source, NotifierList& notifiers)
{
    if (source->getParentId() != m_parentId)
    {
        notifiers <<
            [r = toSharedPointer(this)]
            {
                emit r->statusChanged(r, Qn::StatusChangeReason::Local);
            };
    }
    base_type::updateInternal(source, notifiers);
}

QString CameraResource::idForToStringFromPtr() const
{
    return QnResource::idForToStringFromPtr();
}

void CameraResource::setAuthToCameraGroup(
    const QnVirtualCameraResourcePtr& camera,
    const QAuthenticator& authenticator)
{
    NX_ASSERT(camera->isMultiSensorCamera() || camera->isNvr());
    if (!camera->resourcePool())
        return;

    const auto groupId = camera->getGroupId();
    NX_ASSERT(!groupId.isEmpty());
    if (groupId.isEmpty())
        return;

    auto sensors = camera->resourcePool()->getResources<QnVirtualCameraResource>(
        [groupId](const QnVirtualCameraResourcePtr& camera)
        {
            return camera->getGroupId() == groupId;
        });

    for (const auto& sensor: sensors)
    {
        sensor->setAuth(authenticator);
        sensor->savePropertiesAsync();
    }
}

QnAspectRatio CameraResource::aspectRatioRotated() const
{
    return QnAspectRatio::isRotated90(forcedRotation().value_or(0))
        ? aspectRatio().inverted()
        : aspectRatio();
}

bool CameraResource::canSwitchPtzPresetTypes() const
{
    const auto capabilities = getPtzCapabilities();
    if (!(capabilities & Ptz::Capability::nativePresets))
        return false;

    if (capabilities & Ptz::Capability::disabledNxPresets)
        return false;

    // Check if our server can emulate presets.
    return (capabilities & Ptz::Capability::absolutePanTiltZoomRotation)
        && (capabilities & Ptz::Capability::positioningDeviceLogical);
}

bool CameraResource::isWebPageSupported() const
{
    if (hasFlags(Qn::virtual_camera))
        return false;

    const bool isNetworkLink = hasCameraCapabilities(
        nx::vms::api::DeviceCapabilities(nx::vms::api::DeviceCapability::customMediaUrl)
        | nx::vms::api::DeviceCapability::fixedQuality);
    if (isNetworkLink)
        return false;

    const bool isUsbDevice = getVendor() == "usb_cam" && getMAC().isNull()
        && sourceUrl(Qn::CR_LiveVideo).isEmpty() && sourceUrl(Qn::CR_SecondaryLiveVideo).isEmpty();
    if (isUsbDevice)
        return false;

    return true;
}

bool CameraResource::isVideoQualityAdjustable() const
{
    const auto recordingParamsForbidden = [this]()
    {
        // This parameter can never be overridden. Just read the Resource type info.
        QnResourceTypePtr resourceType = qnResTypePool->getResourceType(getTypeId());
        return resourceType
            && resourceType->hasParam(nx::vms::api::device_properties::kNoRecordingParams);
    };

    return hasVideo() && !recordingParamsForbidden()
        && !hasCameraCapabilities(nx::vms::api::DeviceCapability::fixedQuality);
}

bool CameraResource::isOnvifDevice() const
{
    return hasCameraCapabilities(nx::vms::api::DeviceCapability::isOnvif);
}

nx::vms::api::ExtendedCameraOutputs CameraResource::extendedOutputs() const
{
    nx::vms::api::ExtendedCameraOutputs result{};
    for (const auto& port: ioPortDescriptions(Qn::IOPortType::PT_Output))
        result |= port.extendedCameraOutput();
    return result;
}

bool CameraResource::supportsSchedule() const
{
    if (hasFlags(Qn::virtual_camera))
        return false;

    if (!hasVideo() && !isAudioSupported())
        return false;

    return !isDtsBased();
}

bool CameraResource::canApplySchedule(const QnScheduleTaskList& schedule,
    bool dualStreamingAllowed,
    bool motionDetectionAllowed,
    bool objectDetectionAllowed)
{
    return std::ranges::all_of(schedule,
        [&](const QnScheduleTask& task)
        {
            return canApplyScheduleTask(
                task, dualStreamingAllowed, motionDetectionAllowed, objectDetectionAllowed);
        });
}

bool CameraResource::canApplySchedule(const QnScheduleTaskList& schedule) const
{
    return canApplySchedule(schedule,
        hasDualStreaming() && isSecondaryStreamRecorded(),
        isMotionDetectionActive(),
        !supportedObjectTypes().empty());
}

int CameraResource::motionWindowCount() const
{
    QString val = getProperty(nx::vms::api::device_properties::kMotionWindowCnt);
    return val.toInt();
}

int CameraResource::motionMaskWindowCount() const
{
    QString val = getProperty(nx::vms::api::device_properties::kMotionMaskWindowCnt);
    return val.toInt();
}

int CameraResource::motionSensWindowCount() const
{
    QString val = getProperty(nx::vms::api::device_properties::kMotionSensWindowCnt);
    return val.toInt();
}

void CameraResource::setRecordBeforeMotionSec(int value)
{
    NX_MUTEX_LOCKER lock(&m_attributesMutex);
    m_userAttributes.recordBeforeMotionSec = value;
}

void CameraResource::setRecordAfterMotionSec(int value)
{
    NX_MUTEX_LOCKER lock(&m_attributesMutex);
    m_userAttributes.recordAfterMotionSec = value;
}

void CameraResource::setTrustCameraTime(bool value)
{
    setProperty(nx::vms::api::device_properties::kTrustCameraTime, boolToPropertyStr(value));
}

void CameraResource::setUseBitratePerGop(bool value)
{
    setProperty(nx::vms::api::device_properties::kBitratePerGOP, boolToPropertyStr(value));
}

void CameraResource::setRemoteArchiveMotionDetectionEnabled(bool value)
{
    const QString valueStr = value ? QString() : QnLexical::serialized(value);
    setProperty(nx::vms::api::device_properties::kRemoteArchiveMotionDetectionKey, valueStr);
}

void CameraResource::setRemoteArchiveSynchronizationEnabled(bool value)
{
    if (!hasCameraCapabilities(nx::vms::api::DeviceCapability::remoteArchive))
        return;

    setProperty(nx::vms::api::device_properties::kRemoteArchiveSynchronizationEnabled,
        value == defaultRemoteArchiveSynchronizationEnabledState()
            ? QString()
            : boolToPropertyStr(value));
}

void CameraResource::setIgnoreTimeZone(bool value)
{
    NX_ASSERT(hasFlags(Qn::virtual_camera));
    setProperty(kVirtualCameraIgnoreTimeZone, value ? "true" : "");
}

void CameraResource::setUserDefinedGroupName(const QString& value)
{
    {
        NX_MUTEX_LOCKER lock(&m_attributesMutex);
        if (m_userAttributes.userDefinedGroupName == value)
            return;

        m_userAttributes.userDefinedGroupName = value;
    }
    emit groupNameChanged(::toSharedPointer(this));
}

void CameraResource::setCameraHotspots(const nx::vms::common::CameraHotspotDataList& hotspots)
{
    nx::vms::common::CameraHotspotDataList savedHotspots;

    std::ranges::copy_if(hotspots,
        std::back_inserter(savedHotspots),
        [](const auto& hotspot) { return hotspot.isValid(); });

    for (auto& hotspot: savedHotspots)
        hotspot.fixupData();

    setProperty(nx::vms::api::device_properties::kCameraHotspotsData,
        !savedHotspots.empty()
            ? QString::fromStdString(nx::reflect::json::serialize(savedHotspots))
            : QString());
}

void CameraResource::setCameraHotspotsEnabled(bool enabled)
{
    if (enabled != cameraHotspotsEnabled())
        setProperty(nx::vms::api::device_properties::kCameraHotspotsEnabled,
            QnLexical::serialized(enabled));
}

void CameraResource::setFailoverPriority(Qn::FailoverPriority value)
{
    {
        NX_MUTEX_LOCKER lock(&m_attributesMutex);
        if (m_userAttributes.failoverPriority == value)
            return;

        m_userAttributes.failoverPriority = value;
    }
    emit failoverPriorityChanged(::toSharedPointer(this));
}

void CameraResource::setForcedProfile(const QString& token, nx::vms::api::StreamIndex index)
{
    using namespace nx::vms::api;
    setProperty(index == StreamIndex::primary
            ? nx::vms::api::device_properties::kForcedPrimaryProfile
            : nx::vms::api::device_properties::kForcedSecondaryProfile,
        token);
}

void CameraResource::setPtzPanTiltSensitivity(const QPointF& value)
{
    setProperty(nx::vms::api::device_properties::kPtzPanTiltSensitivity,
        QString(QJson::serialized(QPointF(
            std::clamp(value.x(), Ptz::kMinimumSensitivity, Ptz::kMaximumSensitivity),
            value.y() > 0.0
                ? std::clamp(value.y(), Ptz::kMinimumSensitivity, Ptz::kMaximumSensitivity)
                : 0.0))));
}

void CameraResource::setPtzPanTiltSensitivity(const qreal& uniformValue)
{
    setPtzPanTiltSensitivity(QPointF(uniformValue, 0.0 /*uniformity flag*/));
}

void CameraResource::setTwoWayAudioEnabled(bool enabled)
{
    if (!NX_ASSERT(
            !hasFlags(Qn::virtual_camera), "Two way audio isn't configurable for virtual cameras"))
    {
        return;
    }

    if (!audioOutputDeviceId().isNull() && !cameraExists(resourcePool(), audioOutputDeviceId()))
        setAudioOutputDeviceId({});

    if (enabled != isTwoWayAudioEnabled())
        setProperty(
            nx::vms::api::device_properties::kTwoWayAudioEnabled, QnLexical::serialized(enabled));
}

void CameraResource::setAudioOutputDeviceId(const nx::Uuid& deviceId)
{
    if (!NX_ASSERT(deviceId != getId(), "Only another device may act as audio output override"))
        return;

    if (!NX_ASSERT(!hasFlags(Qn::virtual_camera),
            "Audio output override cannot be set for a virtual camera"))
    {
        return;
    }

    if (deviceId == audioOutputDeviceId())
        return;

    if (deviceId.isNull())
    {
        // Null QString is always stored instead of string representation of null nx::Uuid to
        // prevent false property change notifications.
        setProperty(nx::vms::api::device_properties::kAudioOutputDeviceId, QString());
        return;
    }

    setProperty(nx::vms::api::device_properties::kAudioOutputDeviceId, deviceId.toSimpleString());
}

void CameraResource::setMaxPeriod(std::chrono::seconds value)
{
    NX_MUTEX_LOCKER lock(&m_attributesMutex);
    m_userAttributes.maxArchivePeriodS = value;
}

void CameraResource::setPrimaryStreamRecorded(bool value)
{
    const QString valueStr = value ? "" : "1";
    setProperty(nx::vms::api::device_properties::kDontRecordPrimaryStreamKey, valueStr);
}

void CameraResource::setSecondaryStreamRecorded(bool value)
{
    if (!hasDualStreamingInternal() && isDualStreamingDisabled())
        return;

    const QString valueStr = value ? "" : "1";
    setProperty(nx::vms::api::device_properties::kDontRecordSecondaryStreamKey, valueStr);
}

void CameraResource::setRecordAudio(bool value)
{
    const QString valueStr = value ? "" : "1";
    setProperty(nx::vms::api::device_properties::kDontRecordAudio, valueStr);
}

void CameraResource::setMediaPort(int value)
{
    if (value != mediaPort())
        setProperty(mediaPortKey(), value > 0 ? QString::number(value) : QString());
}

void CameraResource::setPreferredServerId(const nx::Uuid& value)
{
    NX_MUTEX_LOCKER lock(&m_attributesMutex);
    m_userAttributes.preferredServerId = value;
}

void CameraResource::updatePreferredServerId()
{
    if (preferredServerId().isNull())
        setPreferredServerId(getParentId());
}

void CameraResource::setMotionRegionList(const QList<QnMotionRegion>& maskList)
{
    auto data = serializeMotionRegionList(maskList).toLatin1();
    {
        NX_MUTEX_LOCKER lock(&m_attributesMutex);
        if (m_userAttributes.motionMask == data)
            return;

        m_userAttributes.motionMask = data;

        // TODO: This code does not work correctly when motion type is `default` or `none`.
        if (m_userAttributes.motionType != nx::vms::api::MotionType::software)
        {
            for (int i = 0; i < getVideoLayout()->channelCount(); ++i)
                setMotionMaskPhysical(i);
        }
    }
    emit motionRegionChanged(::toSharedPointer(this));
}

} // namespace nx::vms::client::core
