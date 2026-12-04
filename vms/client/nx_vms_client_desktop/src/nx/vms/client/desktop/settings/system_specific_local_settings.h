// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <map>
#include <set>

#include <QtCore/QString>

#include <nx/utils/property_storage/storage.h>
#include <nx/utils/software_version.h>
#include <nx/vms/client/desktop/radass/radass_types.h>
#include <nx/vms/client/desktop/system_context_aware.h>
#include <nx/vms/client/desktop/system_update/update_contents.h>

#include "types/system_update_state.h"

namespace nx::vms::client::desktop {

/**
 * Settings which are stored locally on the client side but specific to the given System.
 */
class SystemSpecificLocalSettings:
    public nx::utils::property_storage::Storage,
    public SystemContextAware
{
    Q_OBJECT

public:
    SystemSpecificLocalSettings(SystemContext* systemContext);

    Property<std::map<QString, qint64>> licenseLastWarningTime{this, "licenseLastWarningTime"};

    // Updates-related settings.

    /** Do not show update notification for the selected version. */
    Property<nx::utils::SoftwareVersion> ignoredUpdateVersion{this, "ignoredUpdateVersion"};

    Property<SystemUpdateState> updateState{this, "updateState"};

    /** Latest known update info. */
    Property<UpdateDeliveryInfo> updateDeliveryInfo{this, "updateDeliveryInfo"};

    /** Estimated update delivery date (in msecs since epoch). */
    Property<qint64> updateDeliveryDate{this, "updateDeliveryDate"};

    Property<bool> desktopCameraWasUsedAtPreviousLogin{this,
        "desktopCameraWasUsedAtPreviousLogin"};

    /** List of muted layout item ids.
     *
     * Note that the fact that we're only saving item ids here means that we need to GC them
     * somehow. We do this on save just by checking the ids that we have against all items in
     * the resource pool. This works because even live viewers have access to layout resources
     * for all other users (even though they don't see them in the UI). */
    Property<std::set<nx::Uuid>> mutedItemIds{this, "mutedItemIds"};

    /** Notification of Channel Partner User on a site was closed by user */
    Property<bool> channelPartnerUserNotificationClosed{this,
        "channelPartnerUserNotificationClosed"};

    /** Users who closed the SaaS Promo informer on a site. */
    Property<std::set<nx::Uuid>> saasPromoClosedUserIds{this, "saasPromoClosedUserIds"};

    Property<RadassModeByLayoutItemIdHash> localLayoutItemRadassModes{this,
        "localLayoutItemRadassModes"};

    void resetWarningsForAllSystems();
};

} // namespace nx::vms::client::desktop
