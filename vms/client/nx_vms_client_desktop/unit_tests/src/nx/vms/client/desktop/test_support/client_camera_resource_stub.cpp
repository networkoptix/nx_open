// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "client_camera_resource_stub.h"

#include <core/resource/camera_media_stream_info.h>
#include <nx/fusion/model_functions.h>
#include <nx/utils/std_helpers.h>

namespace nx::vms::client::desktop::test {

namespace {

/** Client Camera Resource requires a non-null type id. */
const nx::Uuid kTypeId("{72d232d7-0c67-4d8e-b5a8-a0d5075ff3a4}");

} // namespace

ClientCameraResourceStub::ClientCameraResourceStub(Qn::LicenseType licenseType):
    ClientCameraResourceStub({1920, 1080}, {640, 480}, licenseType)
{
}

ClientCameraResourceStub::ClientCameraResourceStub(
    const QSize& primaryResolution, const QSize& secondaryResolution, Qn::LicenseType licenseType):
    base_type(kTypeId),
    m_licenseType(licenseType)
{
    setIdUnsafe(nx::Uuid::createUuid());
    setPhysicalId("physical_" + nx::Uuid::createUuid().toSimpleString());
    setMAC(nx::utils::MacAddress::random());
    addFlags(Qn::server_live_cam);
    setForceUsingLocalProperties();

    CameraMediaStreams mediaStreams{{{StreamIndex::primary, primaryResolution}}};
    if (secondaryResolution.isValid())
        mediaStreams.streams.push_back({StreamIndex::secondary, secondaryResolution});

    setProperty(nx::vms::api::device_properties::kMediaStreams,
        QString::fromUtf8(QJson::serialized(mediaStreams)));

    setHasDualStreaming(secondaryResolution.isValid());
}

bool ClientCameraResourceStub::setProperty(
    const QString& key, const QString& value, bool markDirty)
{
    base_type::setProperty(key, value, markDirty);
    emitPropertyChanged(key, QString(), value);
    return false;
}

void ClientCameraResourceStub::setHasDualStreaming(bool value)
{
    m_hasDualStreaming = value;
    resetCachedValues();
}

bool ClientCameraResourceStub::hasDualStreamingInternal() const
{
    return m_hasDualStreaming.value_or(base_type::hasDualStreamingInternal());
}

void ClientCameraResourceStub::markCameraAsNvr()
{
    setDeviceType(nx::vms::api::DeviceType::nvr);
    m_licenseType = Qn::LC_Bridge;
    emit licenseTypeChanged(toSharedPointer(this));
}

Qn::LicenseType ClientCameraResourceStub::calculateLicenseType() const
{
    return m_licenseType;
}

void ClientCameraResourceStub::setStreamResolution(StreamIndex index, const QSize& resolution)
{
    if (!NX_ASSERT((index == StreamIndex::primary || index == StreamIndex::secondary)
            && resolution.isValid()))
    {
        return;
    }

    auto mediaStreams = QJson::deserialized<CameraMediaStreams>(
        getProperty(nx::vms::api::device_properties::kMediaStreams).toUtf8());

    const auto iter = std::find_if(mediaStreams.streams.begin(),
        mediaStreams.streams.end(),
        [index](const CameraMediaStreamInfo& item) { return item.getEncoderIndex() == index; });

    if (iter != mediaStreams.streams.end())
        iter->resolution = CameraMediaStreamInfo::resolutionToString(resolution);
    else
        mediaStreams.streams.push_back({index, resolution});

    setProperty(nx::vms::api::device_properties::kMediaStreams,
        QString::fromUtf8(QJson::serialized(mediaStreams)));
}

void ClientCameraResourceStub::setAnalyticsObjectsEnabled(bool value, const nx::Uuid& engineId)
{
    if (value)
        m_supportedObjectTypes = {{engineId, {"object"}}};
    else
        m_supportedObjectTypes.clear();

    emit compatibleObjectTypesMaybeChanged(toSharedPointer(this));
}

ClientCameraResourceStub::AnalyticsEntitiesByEngine ClientCameraResourceStub::supportedObjectTypes(
    bool filterByEngines) const
{
    return !m_supportedObjectTypes.empty()
        ? m_supportedObjectTypes.toStdMap()
        : base_type::supportedObjectTypes(filterByEngines);
}

std::set<nx::Uuid> ClientCameraResourceStub::enabledAnalyticsEngines() const
{
    return !m_supportedObjectTypes.empty()
        ? nx::toStdSet(m_supportedObjectTypes.keys())
        : base_type::enabledAnalyticsEngines();
}

} // namespace nx::vms::client::desktop::test
