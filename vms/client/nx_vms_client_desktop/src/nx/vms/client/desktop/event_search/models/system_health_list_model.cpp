// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "system_health_list_model.h"

#include <QtWidgets/QWidget>

#include <client/client_globals.h>
#include <core/resource/resource.h>
#include <core/resource/user_resource.h>
#include <nx/utils/metatypes.h>
#include <nx/vms/client/desktop/event_search/right_panel_globals.h>
#include <nx/vms/client/desktop/menu/action_manager.h>
#include <nx/vms/client/desktop/settings/show_once_settings.h>
#include <nx/vms/client/desktop/settings/system_specific_local_settings.h>
#include <nx/vms/client/desktop/system_context.h>
#include <nx/vms/client/desktop/system_health/system_health_state.h>
#include <nx/vms/client/desktop/window_context.h>
#include <ui/common/notification_levels.h>
#include <ui/workbench/workbench_context.h>
#include <utils/common/delayed.h>

#include "private/system_health_list_model_p.h"

namespace nx::vms::client::desktop {

namespace {

static const auto kDisplayTimeout = std::chrono::milliseconds(12500);
constexpr int kPaddings = 16;
constexpr int kMaxInvalidScheduleTooltipWidth = 320;

} // namespace

using MessageType = nx::vms::common::system_health::MessageType;

SystemHealthListModel::SystemHealthListModel(WindowContext* context, QObject* parent):
    base_type(parent),
    WindowContextAware(context),
    d(new Private(this))
{
    setSystemContext(context->system());
}

SystemHealthListModel::~SystemHealthListModel()
{
}

int SystemHealthListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : d->count();
}

QVariant SystemHealthListModel::data(const QModelIndex& index, int role) const
{
    if (!isValid(index))
        return QVariant();

    switch (role)
    {
        case Qt::DisplayRole:
            return d->title(index.row());

        case core::TimestampRole:
            return d->timestamp(index.row());

        case core::DecorationPathRole:
            return d->decorationPath(index.row());

        case core::ResourceListRole:
            return QVariant::fromValue(d->displayedResourceList(index.row()));

        case Qt::ToolTipRole:
            return d->toolTip(index.row());

        case Qt::ForegroundRole:
        {
            const auto color = d->color(index.row());
            return color.isValid() ? QVariant::fromValue(color) : QVariant();
        }

        case core::DescriptionTextRole:
            return d->description(index.row());

        case Qn::CommandActionRole:
            return QVariant::fromValue(d->commandAction(index.row()));

        case Qn::TileVisualStyleRole:
            return QVariant::fromValue(d->messageType(index.row()) == MessageType::saasPromo
                ? RightPanel::TileVisualStyle::promo
                : RightPanel::TileVisualStyle::informer);

        case Qn::RemovableRole:
            return d->isCloseable(index.row());

        case Qn::PriorityRole:
            return d->priority(index.row());

        case Qn::NotificationLevelRole:
            return QVariant::fromValue(QnNotificationLevel::valueOf(
                system(), d->message(index.row())));

        case Qn::TimeoutRole:
            return d->locked(index.row())
                ? QVariant()
                : QVariant::fromValue(kDisplayTimeout);

        case Qn::MaximumTooltipSizeRole:
            if (d->messageType(index.row()) == MessageType::cameraRecordingScheduleIsInvalid)
            {
                return QSize(
                    kMaxInvalidScheduleTooltipWidth, mainWindowWidget()->height() - kPaddings);
            }
            break;

        case core::PreviewTimeRole:
            if (d->messageType(index.row()) == MessageType::cameraRecordingScheduleIsInvalid)
                return QVariant(); //< No preview

            break;

        default:
            break;
    }
    return base_type::data(index, role);
}

bool SystemHealthListModel::defaultAction(const QModelIndex& index)
{
    const auto action = d->action(index.row());
    if (action == menu::NoAction)
        return false;

    menu()->triggerIfPossible(action, d->parameters(index.row()));

    switch (d->message(index.row()))
    {
        case MessageType::cloudPromo:
            showOnceSettings()->cloudPromo = true;
            break;

        case MessageType::cloudStorageIsAvailable:
            showOnceSettings()->cloudStorageIsAvailable = true;
            break;

        default:
            break;
    }

    return true;
}

bool SystemHealthListModel::removeRows(int row, int count, const QModelIndex& parent)
{
    if (parent.isValid() || row < 0 || count < 0 || row + count > rowCount())
        return false;

    for (int i = 0; i < count; ++i)
    {
        const auto messageType = d->message(row + i);
        if (messageType == MessageType::cloudPromo)
        {
            // Also called when the message state turns off, not only on user close.
            // Mark it closed only if the state is still on, i.e. the user closed it.
            if (system()->systemHealthState()->state(messageType))
                executeLater([]() { showOnceSettings()->cloudPromo = true; }, this);
            break;
        }
        else if (messageType == MessageType::saasPromo)
        {
            const auto user = system()->user();
            if (user && system()->systemHealthState()->state(messageType))
            {
                executeLater(
                    [this, userId = user->getId()]()
                    {
                        auto userIds = system()->localSettings()->saasPromoClosedUserIds();
                        userIds.insert(userId);
                        system()->localSettings()->saasPromoClosedUserIds = userIds;
                    },
                    this);
            }
            break;
        }
        else if (messageType == MessageType::cloudStorageIsAvailable)
        {
            executeLater([]() { showOnceSettings()->cloudStorageIsAvailable = true; }, this);
            break;
        }
    }

    d->remove(row, count);
    return true;
}

void SystemHealthListModel::setSystemContext(nx::vms::client::core::SystemContext* systemContext)
{
    base_type::setSystemContext(systemContext);
}

} // namespace nx::vms::client::desktop
