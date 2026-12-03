// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <core/resource/camera_resource.h>

#include "resource_fwd.h"

class QAuthenticator;
class QnAbstractStreamDataProvider;

namespace nx::vms::client::core {

class NX_VMS_CLIENT_CORE_API CameraResource: public QnVirtualCameraResource
{
    Q_OBJECT
    using base_type = QnVirtualCameraResource;

public:
    explicit CameraResource(const nx::Uuid& resourceTypeId);

    /**
     * @return User-defined camera name if it is present, default name otherwise.
     */
    virtual QString getName() const override;

    /**
     * Set user-defined camera name.
     */
    virtual void setName(const QString& name) override;

    virtual nx::vms::api::ResourceStatus getStatus() const override;

    virtual Qn::ResourceFlags flags() const override;
    virtual void setParentId(const nx::Uuid& parent) override;

    /** Improved check which includes current user permissions validation. */
    virtual bool hasAudio() const override;

    /** Old servers (5.1-6.2) send the deprecated 'isAudioSupported' property instead. */
    virtual bool isAudioSupported() const override;

    QnAbstractStreamDataProvider* createDataProvider(Qn::ConnectionRole role);

    bool isPtzSupported() const;
    bool isPtzRedirected() const;
    CameraResourcePtr ptzRedirectedTo() const;

    /**
     * Whether client should automatically send PTZ Stop command when camera loses focus.
     * Enabled by default, can be disabled by setting a special resource property.
     */
    bool autoSendPtzStopCommand() const;
    void setAutoSendPtzStopCommand(bool value);

    static void setAuthToCameraGroup(
        const QnVirtualCameraResourcePtr& camera,
        const QAuthenticator& authenticator);

    /**
     * Debug log representation. Used by toString(const T*).
     */
    virtual QString idForToStringFromPtr() const override;

    /** @return frame aspect ratio of a single channel. Accounts for default rotation. */
    QnAspectRatio aspectRatioRotated() const;

    /** Returns true if it is an onvif device camera. */
    bool isOnvifDevice() const;

    /** Whether this camera supports web page. */
    bool isWebPageSupported() const;

    bool isVideoQualityAdjustable() const;

    nx::vms::api::ExtendedCameraOutputs extendedOutputs() const;

    int motionWindowCount() const;
    int motionMaskWindowCount() const;
    int motionSensWindowCount() const;

    void setMotionRegionList(const QList<QnMotionRegion>& maskList);

    /** @return True if recording schedule can be configured for this device. */
    bool supportsSchedule() const;

    /** Checks if all schedule tasks are applicable. */
    static bool canApplySchedule(const QnScheduleTaskList& schedule,
        bool dualStreamingAllowed,
        bool motionDetectionAllowed,
        bool objectDetectionAllowed);

    /** Checks if all schedule tasks are applicable. */
    bool canApplySchedule(const QnScheduleTaskList& schedule) const;

    /**
     * Enable or disable primary stream recording. Even if recording is disabled, the stream still
     * can be used for motion or objects detection.
     */
    void setPrimaryStreamRecorded(bool value);

    /**
     * Enable or disable secondary stream recording. Even if recording is disabled, the stream
     * still can be used for motion or objects detection.
     */
    void setSecondaryStreamRecorded(bool value);

    /** Enable or disable audio track recording for the primary and secondary streams. */
    void setRecordAudio(bool value);

    void setMaxPeriod(std::chrono::seconds value);
    void setRecordBeforeMotionSec(int value);
    void setRecordAfterMotionSec(int value);

    void setFailoverPriority(Qn::FailoverPriority value);

    void setPreferredServerId(const nx::Uuid& value);

    /** If preferred server is not set, assigns current server as preferred. */
    void updatePreferredServerId();

    /**
     * Set group name (the one is show to the user in client). This name is set by user.
     * setDefaultGroupName() name is generally set automatically (e.g., by server).
     */
    void setUserDefinedGroupName(const QString& value);

    void setMediaPort(int value);

    void setTrustCameraTime(bool value);

    void setUseBitratePerGop(bool value);

    /**
     * Enable or disable motion detection in the remote archive. Actual for the virtual devices
     * and for the edge devices (with RemoteArchiveCapability).
     */
    void setRemoteArchiveMotionDetectionEnabled(bool value);

    void setRemoteArchiveSynchronizationEnabled(bool value);

    /**
     * Applicable only to devices with the Qn::virtual_camera flag (the ones that receive footage
     * uploaded by the user). If the value is true, timestamps of the uploaded video files are
     * treated as the client's local time; otherwise, they are treated as UTC.
     */
    void setIgnoreTimeZone(bool value);

    /** Sets whether audio transmitting should be enabled or disabled. */
    void setTwoWayAudioEnabled(bool value);

    /**
     * Sets ID of device which will be used as audio output override for the camera.
     * @param deviceId Valid another device ID expected. Null ID should be set if this device's
     *     own audio output is intended to be used.
     */
    void setAudioOutputDeviceId(const nx::Uuid& deviceId);

    /** Sets whether camera hotspots enabled or not. */
    void setCameraHotspotsEnabled(bool enabled);

    /**
     * Sets camera hotspots descriptions to the resource as is. Data validity is the responsibility
     * of the caller.
     */
    void setCameraHotspots(const nx::vms::common::CameraHotspotDataList& cameraHotspots);

    bool canSwitchPtzPresetTypes() const;

    void setPtzPanTiltSensitivity(const QPointF& value);
    void setPtzPanTiltSensitivity(const qreal& uniformValue);

    /** Manually setup a profile ID to use. */
    void setForcedProfile(const QString& id, nx::vms::api::StreamIndex index);

signals:
    void dataDropped();
    void footageAdded();

protected:
    virtual void updateInternal(const QnResourcePtr& source, NotifierList& notifiers) override;
};

} // namespace nx::vms::client::core
