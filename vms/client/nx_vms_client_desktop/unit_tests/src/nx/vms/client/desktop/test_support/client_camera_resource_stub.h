// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <optional>

#include <nx/vms/client/core/resource/camera_resource.h>

namespace nx::vms::client::desktop::test {

/** Client Camera Resource stub for unit tests. */
class ClientCameraResourceStub: public core::CameraResource
{
    using base_type = core::CameraResource;
    using StreamIndex = nx::vms::api::StreamIndex;

public:
    ClientCameraResourceStub(Qn::LicenseType licenseType = Qn::LC_Professional);
    ClientCameraResourceStub(const QSize& primaryResolution,
        const QSize& secondaryResolution = QSize(),
        Qn::LicenseType licenseType = Qn::LC_Professional);

    virtual bool setProperty(
        const QString& key, const QString& value, bool markDirty = true) override;

    void setHasDualStreaming(bool value);
    void markCameraAsNvr();
    void setStreamResolution(StreamIndex index, const QSize& resolution);

    /** Emulate camera ability to produce analytics objects. */
    void setAnalyticsObjectsEnabled(
        bool value = true, const nx::Uuid& engineId = nx::Uuid::createUuid());

    virtual bool hasDualStreamingInternal() const override;
    virtual AnalyticsEntitiesByEngine supportedObjectTypes(
        bool filterByEngines = true) const override;
    virtual std::set<nx::Uuid> enabledAnalyticsEngines() const override;

protected:
    virtual Qn::LicenseType calculateLicenseType() const override;

private:
    Qn::LicenseType m_licenseType = Qn::LC_Professional;
    std::optional<bool> m_hasDualStreaming;
    QMap<nx::Uuid, std::set<std::string>> m_supportedObjectTypes;
};

using ClientCameraResourceStubPtr = QnSharedResourcePointer<ClientCameraResourceStub>;
using ClientCameraResourceStubList = QnSharedResourcePointerList<ClientCameraResourceStub>;

} // namespace nx::vms::client::desktop::test
