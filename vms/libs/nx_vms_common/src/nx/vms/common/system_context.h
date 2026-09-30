// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QObject>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/log/assert.h>
#include <nx/utils/uuid.h>

#include "system_context_aware.h" //< Forward declarations.

class QnLicensePool;
class QnResourceDataPool;
class QnResourcePropertyDictionary;
class QnResourceStatusDictionary;
class QnRouter;
class QnServerAdditionalAddressesDictionary;
class QnLongRunableCleanup;

namespace nx::analytics::taxonomy {
class AbstractState;
class AbstractStateWatcher;
class DescriptorContainer;
} // namespace nx::analytics::taxonomy;

namespace nx::core::access {
class AccessRightsManager;
class GlobalPermissionsWatcher;
class ResourceAccessSubjectHierarchy;
} // namespace nx::core::access

namespace nx::metric { struct Storage; }
namespace nx::vms::discovery { class AbstractManager; }
namespace nx::vms::event { class RuleManager; }
namespace nx::vms::rules { class Engine; }

namespace nx::network::http {
class ClientPool;
class Credentials;
} // namespace nx::network::http

namespace nx::vms::common {

class AbstractCertificateVerifier;
class DeviceLicenseUsageWatcher;
class VideoWallLicenseUsageWatcher;
class SystemSettings;
class UserGroupManager;
class PixelationSettings;

namespace saas { class ServiceManager; }

/**
 * Storage for the application Resource Context classes. One Resource Context corresponds to one
 * client-server connection. Also there can be separate Resource Context for the local files in the
 * Desktop Client. VMS Server has the only one Resource Context for it's own database connection.
 */
class NX_VMS_COMMON_API SystemContext: public QObject
{
    Q_OBJECT

public:
    /** Various types of system contexts. Some of them require shortened initialization. */
    enum class Mode
    {
        /** Generic System Context for the Desktop or Mobile Client. */
        client,

        /** Generic System Context for the Server. */
        server,

        /** System Context for the cross-system connection. */
        crossSystem,

        /** System Context for the cloud layouts storage. */
        cloudLayouts,

        /** System Context for the unit tests. */
        unitTests,

        // There will be separate type for the local files context in the future.
    };

    /**
     * @param peerId Id of the current peer in the Message Bus. It is persistent and is not changed
     *     between the application runs. See ::peerId() for the details.
     */
    SystemContext(Mode mode, nx::Uuid peerId, QObject* parent = nullptr);
    virtual ~SystemContext();

    Mode mode() const;

    template<typename Target>
    Target* as()
    {
        if (const auto result = qobject_cast<Target*>(this))
            return result;

        NX_ASSERT(false, "Can't cast system context.");
        return nullptr;
    }

    /**
     * Id of the current peer in the Message Bus. It is persistent and is not changed between the
     * application runs. It is stored in the application settings. VMS Server uses it as a Server
     * Resource id. Desktop Client calculates actual peer id depending on the stored persistent id
     * and on the number of the running client instance, so different Client windows have different
     * peer ids.
     */
    virtual const nx::Uuid& peerId() const;

    /**
     * Id of the connection in the Audit Trail and Runtime Info Manager. Must be implemented in
     * descendant classes.
     */
    virtual nx::Uuid auditId() const;

    /**
     * Interface to create SSL certificate validation functors.
     */
    virtual AbstractCertificateVerifier* certificateVerifier() const;

    // TODO: #skolesnik Remove from this base class. Here it only stores the pointer returned by
    // moduleDiscoveryManager(); the checking starts in nx::vms::client::core::SystemContext, and
    // the Server does not need this call at all.
    /**
     * Start checking what VMS Server network interfaces are accessible.
     */
    virtual void startModuleDiscovery(nx::vms::discovery::AbstractManager* moduleDiscoveryManager);

    /**
     * Helper class to find the shortest route to the VMS Server. Can be null, e.g. in unit tests
     * or in the cross-System contexts.
     */
    virtual nx::vms::discovery::AbstractManager* moduleDiscoveryManager() const;

    /**
     * Interface for the Message Bus connection.
     */
    std::shared_ptr<ec2::AbstractECConnection> messageBusConnection() const;

    /**
     * Return current connection credentials. Actual only for client-side contexts only.
     */
    virtual nx::network::http::Credentials credentials() const;

    virtual QnCommonMessageProcessor* messageProcessor() const;

    // TODO: #skolesnik Not used by the Server or by nx_vms_common itself, only by the Clients and
    // the test contexts. Move into nx::vms::client::core::SystemContext if needed, or remove.
    template <class MessageProcessorType, typename ...Args>
    MessageProcessorType* createMessageProcessor(Args... args)
    {
        const auto processor = new MessageProcessorType(this, args...);
        setMessageProcessor(processor);
        return processor;
    }

    // TODO: #skolesnik Not used by the Server or by nx_vms_common itself, only by the Clients and
    // the test contexts. Move into nx::vms::client::core::SystemContext if needed, or remove.
    virtual void deleteMessageProcessor();

    /**
     * List of all licenses, installed in the System.
     */
    virtual QnLicensePool* licensePool() const;

    virtual saas::ServiceManager* saasServiceManager() const;

    /** Watches and notifies when Device license usage is changed in the System. */
    virtual DeviceLicenseUsageWatcher* deviceLicenseUsageWatcher() const;

    /** Watches and notifies when Video Wall license usage is changed in the System. */
    virtual VideoWallLicenseUsageWatcher* videoWallLicenseUsageWatcher() const;

    virtual PixelationSettings* pixelationSettings() const;

    /**
     * List of all Resources in the System. Some data is stored in the external dictionaries.
     */
    virtual QnResourcePool* resourcePool() const;

    /**
     * Information about default Device property values based on Device model.
     */
    virtual QnResourceDataPool* resourceDataPool() const;

    /**
     * Resource external data: status.
     */
    virtual QnResourceStatusDictionary* resourceStatusDictionary() const;

    /**
     * Resource external data: properties.
     */
    virtual QnResourcePropertyDictionary* resourcePropertyDictionary() const;

    /**
     * Information about Servers, storing Device footage.
     */
    virtual QnCameraHistoryPool* cameraHistoryPool() const;

    /**
     * A pool of reusable HTTP connections.
     */
    virtual nx::network::http::ClientPool* httpClientPool() const;

    /**
     * Resource external data: Server additional addresses.
     */
    virtual QnServerAdditionalAddressesDictionary* serverAdditionalAddressesDictionary() const;

    /**
     * List of all peers, connected to the System.
     */
    virtual QnRuntimeInfoManager* runtimeInfoManager() const;

    /**
     * System settings, which do not depend on any Device or Server and are applied globally.
     * Currently stored as Resource Properties for the `admin` User.
     */
    virtual SystemSettings* globalSettings() const;

    /**
     * List of all User Groups.
     */
    virtual UserGroupManager* userGroupManager() const;

    /**
     * Manages which Resources are directly shared with Users or Roles.
     */
    virtual nx::core::access::AccessRightsManager* accessRightsManager() const;

    /**
     * Keeps track of User and User Group own global permissions and notifies about their changes.
     */
    virtual nx::core::access::GlobalPermissionsWatcher* globalPermissionsWatcher() const;

    /**
     * Manages which permissions User has on each of its accessible Resources.
     */
    virtual QnResourceAccessManager* resourceAccessManager() const;

    /**
     * Manages relations between Users and Groups.
     */
    virtual nx::core::access::ResourceAccessSubjectHierarchy* accessSubjectHierarchy() const;

    /**
     * Manages Showreels.
     */
    virtual ShowreelManager* showreelManager() const;

    /**
     * Manages Lookup Lists. Initialized on the server side by default, on the desktop client only
     * after first use. While not initialized, it is accessible but contains no data.
     */
    virtual LookupListManager* lookupListManager() const;

    /**
     * Manages old event rules.
     */
    virtual nx::vms::event::RuleManager* eventRuleManager() const;

    virtual nx::vms::rules::Engine* vmsRulesEngine() const;
    virtual void setVmsRulesEngine(nx::vms::rules::Engine* engine);

    virtual nx::analytics::taxonomy::DescriptorContainer* analyticsDescriptorContainer() const;

    virtual nx::analytics::taxonomy::AbstractStateWatcher* analyticsTaxonomyStateWatcher() const;

    std::shared_ptr<nx::analytics::taxonomy::AbstractState> analyticsTaxonomyState() const;

    virtual std::shared_ptr<nx::metric::Storage> metrics() const;

protected:
    struct NoStateTag
    {
    };

    /**
     * Creates no state and allocates nothing. For the Server only: its ad hoc System Context view
     * overrides every accessor and returns the state the Server module owns. mode() must not be
     * called on such a context.
     * TODO: #skolesnik Remove together with the ad hoc System Context view of the Server.
     */
    explicit SystemContext(NoStateTag);

    virtual void setMessageProcessor(QnCommonMessageProcessor* messageProcessor);
    void setCameraHistoryPool(QnCameraHistoryPool* pool);

signals:
    void credentialsChanged();

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

} // namespace nx::vms::common
