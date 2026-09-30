// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <QtCore/QList>

#include <client_core/local_connection_data.h>
#include <nx/network/http/auth_tools.h>
#include <nx/reflect/instrument.h>
#include <nx/utils/json/qt_containers_reflect.h>
#include <nx/utils/property_storage/storage.h>
#include <nx/utils/uuid.h>
#include <nx/vms/client/core/network/cloud_auth_data.h>
#include <nx/vms/client/core/network/server_certificate_validation_level.h>
#include <nx/vms/client/core/system_logon/connection_data.h>
#include <nx/vms/client/core/watchers/known_server_connections.h>
#include <nx/vms/common/utils/detected_object.h>

#include "search_addresses_info.h"
#include "system_visibility_scope_info.h"

namespace nx::vms::client::core {

class NX_VMS_CLIENT_CORE_API Settings: public nx::utils::property_storage::Storage
{
    Q_OBJECT

public:
    struct InitializationOptions
    {
        /** Use QtKeychain library to store secure settings if possible. */
        bool useKeychain = true;

        /** Use QSettings backend to read old settings during the migration procedure. */
        bool useQSettingsBackend = false;

        /** An optional predefined security key. Used for settings migration. */
        QByteArray securityKey;
    };

    Q_INVOKABLE static QVariant iniConfigValue(const QString& name);

    Settings(const InitializationOptions& options);
    virtual ~Settings() override;

    using SerializableCredentials = nx::network::http::SerializableCredentials;
    // Order is important as we are listing users by the last usage time.
    using SerializableCredentialsList = std::vector<SerializableCredentials>;
    using SystemAuthenticationData = std::unordered_map<nx::Uuid, SerializableCredentialsList>;
    using SystemAuthenticationCacheData = std::unordered_map<QString, std::string>;
    using CloudFeatures = std::unordered_map<std::string, std::string>;

    SecureProperty<CloudFeatures> lastKnownCloudEnabledFeatures{
        this, "lastKnownCloudEnabledFeatures"};

    // System credentials by local system id.
    SecureProperty<SystemAuthenticationData> systemAuthenticationData{
        this, "systemAuthenticationData"};

    Property<QString> locale{this, "locale", {}};

    SecureProperty<SerializableCredentials> cloudCredentials{
        this, "cloudCredentials"};

    SecureProperty<QString> lastCloudFullName{this, "lastCloudFullName"};
    SecureProperty<QString> lastCloudShortName{this, "lastCloudShortName"};

    struct PreferredCloudServer;
    using PreferredCloudServers = QList<PreferredCloudServer>;

    Property<PreferredCloudServers> preferredCloudServers{
        this, "PreferredCloudServers"};

    SecureProperty<ConnectionData> lastConnection{this, "lastConnection"};

    SecureProperty<SystemAuthenticationCacheData> systemAuthenticationCacheData{
        this, "systemAuthenticationCacheData"};

    Property<nx::vms::common::DetectedObjectSettingsMap> detectedObjectSettings{
        this, "detectedObjectSettings"};

    // Password for cloud connections to the old systems. Needed for the compatibility.
    SecureProperty<std::string> digestCloudPassword{this, "digestCloudPassword"};

    using ValidationLevel = network::server_certificate::ValidationLevel;
    Property<ValidationLevel> certificateValidationLevel{
        this, "certificateValidationLevel", ValidationLevel::recommended};

    Property<QHash<nx::Uuid, LocalConnectionData>>
        recentLocalConnections{this, "recentLocalConnections"};

    Property<SystemSearchAddressesHash> searchAddresses{this, "searchAddresses"};

    Property<QList<watchers::KnownServerConnections::Connection>>
        knownServerConnections{this, "knownServerConnections"};

    Property<QSet<QString>> forgottenSystems{this, "forgottenSystems"};

    Property<welcome_screen::TileVisibilityScope> cloudTileScope{
        this, "cloudTileScope", welcome_screen::TileVisibilityScope::DefaultTileVisibilityScope};
    Property<SystemVisibilityScopeInfoHash> tileScopeInfo{this, "tileScopeInfo"};
    Property<welcome_screen::TileScopeFilter> tileVisibilityScopeFilter{
            this,
            "tileVisibilityScopeFilter",
            welcome_screen::TileScopeFilter::AllSystemsTileScopeFilter};

    Property<bool> enableHardwareDecoding{this, "enableHardwareDecoding", true};

    Property<int> maxCloudConnections{this, "maxCloudConnections", 20,
        "Maximum number of Cloud Site connections that can run simultaneously. Once this limit is "
        "reached, additional connections will be established one at a time. This parameter helps "
        "to limit the number of concurrent network requests, reducing overall network load."};

    /** Adapter for the cloudCredentials property. */
    CloudAuthData cloudAuthData() const;

    /** Adapter for the cloudCredentials property. */
    void setCloudAuthData(const CloudAuthData& value);

    /** Adapter for the preferredCloudServers property. */
    nx::Uuid preferredCloudServer(const QString& systemId);

    /** Adapter for the preferredCloudServers property. */
    void setPreferredCloudServer(const QString& systemId, nx::Uuid serverId);

    void setSystemAuthenticationCache(const QString& systemId, std::string cache);
    std::string systemAuthenticationCache(const QString& systemId);

    Property<bool> muteOnAudioTransmit{this, "muteOnAudioTransmit", true,
        "Mute audio output while two way audio is engaged."};

    Property<bool> forceDeployByQrCodeFeature{this, "forceDeployByQrCodeFeature", false,
        "Force using Deploy by QR Code feature in clients."};

    Property<bool> clientMessageBus{this,
        "clientMessageBus",
        false,
        "Receive the Site's changes through the client-only transaction bus. It needs a Server "
        "that accepts WebSocket connections; the default bus also falls back to HTTP. Applies "
        "from the next connection."};

    void storeRecentConnection(
        const nx::Uuid& localSystemId,
        const QString& systemName,
        const nx::utils::SoftwareVersion& version,
        const nx::Url& url);

    void removeRecentConnection(const nx::Uuid& localSystemId);

private:
    void migrateOldSettings();

    void renamePreviousSettings();

    void migrateAllSettingsFrom_v51(Settings* oldSettings);

    // Migration from 4.2 to 5.0.
    void migrateSystemAuthenticationDataFrom_v42(Settings* oldSettings);

    void migrateWelcomeScreenSettingsFrom_v51(Settings* oldSettings);

    void clearInvalidKnownConnections();
};

struct Settings::PreferredCloudServer
{
    QString systemId;
    nx::Uuid serverId;
    bool operator==(const PreferredCloudServer& other) const = default;
};
NX_REFLECTION_INSTRUMENT(Settings::PreferredCloudServer, (systemId)(serverId))

} // namespace nx::vms::client::core
