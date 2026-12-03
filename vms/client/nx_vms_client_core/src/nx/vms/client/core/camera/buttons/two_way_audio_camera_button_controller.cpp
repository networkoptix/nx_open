// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "two_way_audio_camera_button_controller.h"

#include <core/resource/user_resource.h>
#include <nx/audio/audiodevice.h>
#include <nx/vms/client/core/access/access_controller.h>
#include <nx/vms/client/core/application_context.h>
#include <nx/vms/client/core/resource/camera_resource.h>
#include <nx/vms/client/core/resource/screen_recording/desktop_resource.h>
#include <nx/vms/client/core/settings/client_core_settings.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/core/two_way_audio/two_way_audio_controller.h>
#include <nx/vms/client/core/watchers/user_watcher.h>
#include <nx/vms/common/intercom/utils.h>

#if defined(Q_OS_ANDROID)
    #include <QtCore/private/qandroidextras_p.h>
#elif defined(Q_OS_IOS)
    #include <utils/mac_permissions.h>
#endif

namespace nx::vms::client::core {

struct TwoWayAudioCameraButtonController::Private
{
    TwoWayAudioCameraButtonController * const q;
    std::unique_ptr<TwoWayAudioController> controller;
    nx::utils::ScopedConnections connections;
    bool unmuteAudioOnStreamingStop = false;

    void updateButton();

    bool start(const CameraButtonData& button);
    bool stop(const CameraButtonData& button);
    void setButtonChecked(CameraButtonData button, bool checked);

    bool ensurePermissions();
};

void TwoWayAudioCameraButtonController::Private::updateButton()
{
    const auto oldButton = q->firstButton();
    const auto newButton =
        [this]() -> OptionalCameraButtonData
        {
            const auto camera = q->camera();
            if (!camera)
                return {};

            if (!controller->available() || !q->hasRequiredPermissions())
                return {};

            static const auto kTwoWayAudioButtonId =
                nx::Uuid::fromArbitraryData(std::string_view("two_way_camera_button_id"));

            return CameraButtonData {
                .id = kTwoWayAudioButtonId,
                .name = TwoWayAudioCameraButtonController::tr("Microphone"),
                .hint = TwoWayAudioCameraButtonController::tr("Press and hold to speak"),
                .iconName = "mic",
                .type = CameraButtonData::Type::prolonged,
                .enabled = true};
        }();

    if (newButton.has_value() == oldButton.has_value())
        return;

    if (oldButton && controller->started())
        q->cancelAction(oldButton->id);

    if (newButton)
        q->addOrUpdateButton(*newButton); //< Just add new button, there is no the old one.
    else
        q->removeButton(oldButton->id); //< Remove old button since there is no a new one.
}

bool TwoWayAudioCameraButtonController::Private::start(const CameraButtonData& button)
{
    if (!ensurePermissions())
        return false;

    const bool result = controller->start(
        [this, button](bool success)
        {
            if (!success)
            {
                q->removeActiveAction(button.id);
                q->safeEmitActionStarted(button.id, /*success*/ false);
                return;
            }

            if (appContext()->coreSettings()->muteOnAudioTransmit()
                && !nx::audio::AudioDevice::instance()->isMute())
            {
                unmuteAudioOnStreamingStop = true;
                nx::audio::AudioDevice::instance()->setMute(true);
            }

            if (button.type == CameraButtonData::Type::checkable)
                setButtonChecked(button, /*checked*/ true);

            q->safeEmitActionStarted(button.id, /*success*/ true);
        });

    if (!result)
        return false;

    q->addActiveAction(button.id);
    return result;
}

bool TwoWayAudioCameraButtonController::Private::stop(const CameraButtonData& button)
{
    auto unmuteIfNeeded =
        [this]()
        {
            if (!unmuteAudioOnStreamingStop)
                return;

            unmuteAudioOnStreamingStop = false;
            nx::audio::AudioDevice::instance()->setMute(false);
        };

    unmuteIfNeeded();

    return controller->stop(
        [this, button, unmuteIfNeeded](bool success)
        {
            unmuteIfNeeded();

            if (!q->actionIsActive(button.id))
                return;

            q->removeActiveAction(button.id);

            if (button.type == CameraButtonData::Type::checkable)
                setButtonChecked(button, /*checked*/ false);

            q->safeEmitActionStopped(button.id, success);
        });
}

void TwoWayAudioCameraButtonController::Private::setButtonChecked(
    CameraButtonData button,
    bool checked)
{
    button.checked = checked;
    q->addOrUpdateButton(button);
}

bool TwoWayAudioCameraButtonController::Private::ensurePermissions()
{
    // Request permission to record audio here for better user experience.
    // This way we can show an error message if the user denies the permission.
    #if defined(Q_OS_ANDROID)
        // This also serves as a workaround for crashes when Qt asks for the permission itself.
        static const auto kAudioPermission = QStringLiteral("android.permission.RECORD_AUDIO");
        const auto checkFuture = QtAndroidPrivate::checkPermission(kAudioPermission);
        if (checkFuture.result() != QtAndroidPrivate::Authorized)
        {
            return QtAndroidPrivate::requestPermission(kAudioPermission).result()
                == QtAndroidPrivate::Authorized;
        }
    #elif defined(Q_OS_IOS)
        return mac_ensureAudioRecordPermission();
    #endif

    return true;
}

//-------------------------------------------------------------------------------------------------

TwoWayAudioCameraButtonController::TwoWayAudioCameraButtonController(
    CameraButtonData::Group buttonGroup,
    QObject* parent)
    :
    base_type(buttonGroup, Qn::TwoWayAudioPermission, parent),
    d(new Private{.q = this})
{
}

TwoWayAudioCameraButtonController::~TwoWayAudioCameraButtonController()
{
}

void TwoWayAudioCameraButtonController::setResourceInternal(const QnResourcePtr& resource)
{
    d->connections.reset();
    d->controller.reset();

    base_type::setResourceInternal(resource);
    if (!resource)
        return;

    auto systemContext = SystemContext::fromResource(resource);
    if (!NX_ASSERT(systemContext))
        return;

    d->controller = std::make_unique<TwoWayAudioController>(systemContext);
    d->controller->setCamera(resource.dynamicCast<QnVirtualCameraResource>());

    const auto updateControllerSourceId =
        [this, systemContext]()
        {
            const auto user = systemContext->accessController()->user();
            const auto userId = user ? user->getId() : nx::Uuid();
            const auto sourceId = DesktopResource::calculateUniqueId(
                systemContext->peerId(),
                userId);
            d->controller->setSourceId(sourceId);
        };

    d->connections << connect(
        systemContext->accessController(),
        &AccessController::userChanged,
        this,
        updateControllerSourceId);
    updateControllerSourceId();

    d->connections << connect(d->controller.get(), &TwoWayAudioController::startedChanged, this,
        [this]()
        {
            if (d->controller->started())
                return;

            const auto currentButtons = buttonsData();
            if (!currentButtons.empty())
                d->setButtonChecked(currentButtons.front(), /*checked*/ false);
        });

    const auto updateButton = [this]() { d->updateButton(); };
    d->connections << connect(d->controller.get(),
        &TwoWayAudioController::availabilityChanged,
        this,
        updateButton);
    d->connections << connect(this,
        &BaseCameraButtonController::hasRequiredPermissionsChanged,
        this,
        updateButton);
    d->connections << connect(resource.get(), &QnResource::flagsChanged, this, updateButton);
    d->updateButton();
}

bool TwoWayAudioCameraButtonController::setButtonActionState(
    const CameraButtonData& button,
    ActionState state)
{
    if (!NX_ASSERT(d->controller->available() || state == ActionState::inactive))
        return false;

    if (!NX_ASSERT(button.type != CameraButtonData::Type::instant,
        "Two way audio is not supposed to be instant action"))
    {
        return false;
    }

    return state == ActionState::active
        ? d->start(button)
        : d->stop(button);
}

} // namespace nx::vms::client::core
