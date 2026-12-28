// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "camera_diagnostics.h"

#include <QtCore/QCoreApplication>

#include <core/resource/camera_resource.h>
#include <core/resource/device_dependent_strings.h>
#include <nx/reflect/enum_string_conversion.h>
#include <nx/utils/log/assert.h>

class QnCameraDiagnosticsErrorCodeStrings
{
    Q_DECLARE_TR_FUNCTIONS(QnCameraDiagnosticsErrorCodeStrings)

public:
    //!Returns textual description of error with  parameters
    static QString toString(
        CameraDiagnostics::ErrorCode::Value val,
        QnResourcePool* resourcePool,
        const QnVirtualCameraResourcePtr& device,
        const QList<QString>& errorParams)
    {
        using namespace CameraDiagnostics::ErrorCode;

        QnCameraDeviceStringSet detailsRebootRestore(
            tr("Please try to reboot the device, then restore factory defaults on the web-page."),
            tr("Please try to reboot the camera, then restore factory defaults on the web-page."),
            tr("Please try to reboot the I/O module, then restore factory defaults on the web-page.")
        );

        QnCameraDeviceStringSet detailsPluggedReboot(
            tr("Make sure the device is plugged into the network. Try to reboot the device."),
            tr("Make sure the camera is plugged into the network. Try to reboot the camera."),
            tr("Make sure the I/O module is plugged into the network. Try to reboot the I/O module.")
        );

        QString firmwareSupport = tr("Finally, try to update firmware. If the problem persists, please contact support.");

        auto getParam = [&errorParams](int index)
        {
            QString result;
            if (errorParams.size() > index)
                result = errorParams[index];

            return result.isEmpty()
                ? tr("(unknown)")
                : result;
        };

        // Pre-cache to simplify format strings
        const QString p1 = getParam(0);
        const QString p2 = getParam(1);

        QStringList errorMessageParts;
        switch (val)
        {
            case noError:
            {
                errorMessageParts
                    << tr("OK");
                break;
            }
            case mediaServerUnavailable:
            {
                errorMessageParts
                    << tr("Server %1 is not available.").arg(p1)
                    << tr("Check that Server is up and running.");
                break;
            }
            case mediaServerBadResponse:
            {
                errorMessageParts
                    << tr("Received bad response from Server %1: \"%2\".").arg(p1).arg(p2)
                    << tr("Check if Server is up and has the proper version.");
                break;
            }
            case cannotEstablishConnection:
            {
                errorMessageParts
                    << tr("Cannot connect to http port %1.").arg(p1)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsPluggedReboot, device);
                break;
            }
            case cannotOpenCameraMediaPort:
            {
                errorMessageParts
                    << tr("Cannot open media URL %1. Failed to connect to media port %2.").arg(p1).arg(p2)
                    << tr("Make sure port %1 is accessible (e.g. forwarded).").arg(p2)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsRebootRestore, device);
                break;
            }
            case liveVideoIsNotSupportedError:
            {
                errorMessageParts
                    << tr("Camera was restored from archive. Delete the camera and add it again to view Live video.");
                break;
            }
            case connectionClosedUnexpectedly:
            {
                errorMessageParts
                    << tr("Cannot open media URL %1. Connection to port %2 was closed unexpectedly.").arg(p1).arg(p2)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsPluggedReboot, device);
                break;
            }
            case responseParseError:
            {
                QnCameraDeviceStringSet detailsBase(
                    tr("Could not parse device response. URL %1, request name %2.").arg(p1).arg(p2),
                    tr("Could not parse camera response. URL %1, request name %2.").arg(p1).arg(p2),
                    tr("Could not parse I/O module response. URL %1, request name %2.").arg(p1).arg(p2)
                );

                errorMessageParts
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsBase, device)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsRebootRestore, device)
                    << firmwareSupport;
                break;
            }
            case noMediaTrack:
            {
                errorMessageParts << tr("No supported media tracks at URL %1.").arg(p1)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsRebootRestore, device)
                    << firmwareSupport;
                break;
            }
            case notAuthorised:
            {
                errorMessageParts << tr("Not authorized. URL %1.").arg(p1);
                break;
            }
            case unsupportedProtocol:
            {
                errorMessageParts
                    << tr("Cannot open media URL %1. Unsupported media protocol %2.").arg(p1).arg(p2)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsRebootRestore, device)
                    << firmwareSupport;
                break;
            }
            case cannotConfigureMediaStream:
            {
                QnCameraDeviceStringSet detailsBase(
                    tr("If disabled, try to enable Recording and decrease FPS in Device Settings "
                        "(error \"%1\").").arg(p1),
                    tr("If disabled, try to enable Recording and decrease FPS in Camera Settings "
                        "(error \"%1\").").arg(p1),
                    tr("If disabled, try to enable Recording in I/O Module Settings "
                        "(error \"%1\").").arg(p1)
                );
                QnCameraDeviceStringSet detailsAdvanced(
                    tr("If it does not help, restore factory defaults on the device web-page."),
                    tr("If it does not help, restore factory defaults on the camera web-page."),
                    tr("If it does not help, restore factory defaults on the I/O module web-page.")
                );

                errorMessageParts
                    << tr("Failed to configure parameter %1.").arg(p1)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsBase, device)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsAdvanced, device)
                    << firmwareSupport;
                break;
            }
            case requestFailed:
            {
                QnCameraDeviceStringSet detailsBase(
                    tr("Device request \"%1\" failed with error \"%2\".").arg(p1).arg(p2),
                    tr("Camera request \"%1\" failed with error \"%2\".").arg(p1).arg(p2),
                    tr("I/O Module request \"%1\" failed with error \"%2\".").arg(p1).arg(p2)
                );
                errorMessageParts
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsBase, device)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsRebootRestore, device)
                    << firmwareSupport;
                break;
            }
            case notImplemented:
            {
                QnCameraDeviceStringSet details(
                    tr("Unknown device issue."),
                    tr("Unknown camera issue."),
                    tr("Unknown I/O module issue.")
                );

                errorMessageParts
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, details, device)
                    << tr("Please contact support.");
                break;
            }
            case ioError:
            {
                errorMessageParts
                    << tr("An input/output error has occurred. OS message: \"%1\".").arg(p1)
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, detailsPluggedReboot, device);
                break;
            }
            case serverTerminated:
            {
                errorMessageParts << tr("Server has been stopped.");
                break;
            }
            case cameraInvalidParams:
            {
                QnCameraDeviceStringSet details(
                    tr("Invalid data was received from the device. Details: \"%1\".").arg(p1),
                    tr("Invalid data was received from the camera. Details: \"%1\".").arg(p1),
                    tr("Invalid data was received from the I/O module. Details: \"%1\".").arg(p1)
                );

                errorMessageParts
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, details, device);
                break;
            }
            case cameraOldFirmwareError:
            {
                errorMessageParts <<
                    tr("Please update firmware. "
                       "Minimal supported version is %1. Current version is %2").arg(p1).arg(p2);
                break;
            }
            case badMediaStream:
            {
                QnCameraDeviceStringSet details(
                    tr("Too many media errors. Please open device issues dialog for more details."),
                    tr("Too many media errors. Please open camera issues dialog for more details."),
                    tr("Too many media errors. Please open I/O module issues dialog for more details.")
                );

                errorMessageParts
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, details, device);
                break;
            }
            case noMediaStream:
            {
                errorMessageParts
                    << tr("Media stream is opened but no media data was received.");
                break;
            }
            case initializationInProgress:
            {
                QnCameraDeviceStringSet details(
                    tr("Device initialization process is in progress."),
                    tr("Camera initialization process is in progress."),
                    tr("I/O Module initialization process is in progress.")
                );

                errorMessageParts
                    << QnDeviceDependentStrings::getNameFromSet(resourcePool, details, device);
                break;
            }
            case pluginError:
            {
                errorMessageParts << tr("Plugin error. %1").arg(p1);
                break;
            }
            case pluginIsUnavailable:
            {
                errorMessageParts << tr("Plugin is unavailable");
                break;
            }
            case internalServerError:
            {
                errorMessageParts << tr("Internal server error. %1").arg(p1);
                break;
            }
            case encryptedConnectionFailed:
            {
                const auto failure =
                    nx::reflect::enumeration::fromStringStrict<
                        CameraDiagnostics::EncryptedStreamFailure>(
                        errorParams.value(0).toStdString())
                        .value_or(CameraDiagnostics::EncryptedStreamFailure::connectionFailed);
                const QString url = errorParams.value(1);
                const QString details = errorParams.value(2);
                const QString relaxPolicy = tr(
                    "If unencrypted streams are acceptable for this "
                    "Site, select \"Require encrypted device control, prefer encrypted "
                    "streaming\" in Site Administration > Security.");
                switch (failure)
                {
                    case CameraDiagnostics::EncryptedStreamFailure::notSupported:
                        errorMessageParts
                            << tr("The camera does not support encrypted video streaming.")
                            << tr("Update the camera firmware.") << relaxPolicy;
                        break;
                    case CameraDiagnostics::EncryptedStreamFailure::noStreamUrl:
                        errorMessageParts
                            << tr("Cannot get the address of the encrypted stream from the camera.")
                            << tr("Enable encrypted streaming on the camera web page.");
                        break;
                    case CameraDiagnostics::EncryptedStreamFailure::connectionFailed:
                        errorMessageParts
                            << tr("Cannot establish an encrypted connection to %1.").arg(url)
                            << tr("Make sure the port is accessible (e.g. forwarded), or set "
                                  "Secure Media Port in Camera Settings > Expert.");
                        break;
                }
                if (!details.isEmpty())
                    errorMessageParts << tr("Details: \"%1\".").arg(details);
                break;
            }
            default:
            {
                QStringList nonEmptyParams = errorParams;
                nonEmptyParams.removeAll(QString());

                errorMessageParts << tr("Unknown error. Please contact support.");
                if (!nonEmptyParams.isEmpty())
                {
                    errorMessageParts << QString() << QString()
                        << tr("Parameters:")
                        << nonEmptyParams.join(", ");
                }
                break;
            }
        }

        return errorMessageParts.join('\n');
    }
};


namespace CameraDiagnostics {

namespace Step {

QString toString(Value val)
{
    return QString::fromStdString(nx::reflect::enumeration::toString(val));
}

Value fromString(const QString& str)
{
    return nx::reflect::enumeration::fromStringStrict<Value>(str.toStdString()).value_or(none);
}

} // namespace Step

namespace ErrorCode {

QString toString(
    Value val,
    QnResourcePool* resourcePool,
    const QnVirtualCameraResourcePtr &device,
    const ErrorParams& errorParams)
{
    return QnCameraDiagnosticsErrorCodeStrings::toString(val, resourcePool, device, errorParams);
}

QString toString(int val,
    QnResourcePool* resourcePool,
    const QnVirtualCameraResourcePtr &device,
    const ErrorParams& errorParams)
{
    return toString(static_cast<Value>(val), resourcePool, device, errorParams);
}

} // namespace ErrorCode


Result::Result():
    errorCode(ErrorCode::noError)
{
}

Result::Result(
    ErrorCode::Value _errorCode,
    const QString& param1,
    const QString& param2)
    :
    errorCode(_errorCode)
{
    errorParams.push_back(param1);
    errorParams.push_back(param2);
}

Result::operator bool() const
{
    return isOk();
}

bool Result::isOk() const
{
    return errorCode == ErrorCode::noError;
}

bool Result::isUnauthorized() const
{
    return errorCode == ErrorCode::notAuthorised;
}

QString Result::toString(
    QnResourcePool* resourcePool) const
{
    return ErrorCode::toString(errorCode, resourcePool, {}, errorParams);
}

QString Result::toString(
    QnResourcePool* resourcePool,
    const QnVirtualCameraResourcePtr& device) const
{
    return ErrorCode::toString(errorCode, resourcePool, device, errorParams);
}

nx::media::StreamEvent Result::toMediaStreamEvent() const
{
    switch (errorCode)
    {
        case ErrorCode::tooManyOpenedConnections:
            return nx::media::StreamEvent::tooManyOpenedConnections;
        case ErrorCode::canNotDecryptMedia:
            return nx::media::StreamEvent::cannotDecryptMedia;
        default:
            return nx::media::StreamEvent::noEvent;
    }
}

EncryptedConnectionFailedResult::EncryptedConnectionFailedResult(
    EncryptedStreamFailure failure, const nx::Url& url, const QString& details):
    Result(ErrorCode::encryptedConnectionFailed,
        QString::fromStdString(nx::reflect::enumeration::toString(failure)),
        urlToStr(url))
{
    errorParams << details;
}

QString Result::urlToStr(const nx::Url& value) const
{
    return value.toString(QUrl::RemoveUserInfo);
}

} // namespace CameraDiagnostics
