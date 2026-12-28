// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "client_core_globals.h"

#include <nx/reflect/enum_string_conversion.h>

namespace nx::vms::client::core {

template<typename Visitor>
constexpr auto nxReflectVisitAllEnumItems(CoreItemDataRole*, Visitor&& visitor)
{
    using CoreItem = nx::reflect::enumeration::Item<CoreItemDataRole>;

    return visitor(
#define IDR_CORE_ITEM(I) CoreItem{CoreItemDataRole::I, #I}

        IDR_CORE_ITEM(ItemZoomRectRole),

        IDR_CORE_ITEM(ResourceRole),
        IDR_CORE_ITEM(RawResourceRole),
        IDR_CORE_ITEM(LayoutResourceRole),
        IDR_CORE_ITEM(MediaServerResourceRole),

        IDR_CORE_ITEM(ResourceNameRole),
        IDR_CORE_ITEM(ResourceStatusRole),
        IDR_CORE_ITEM(DurationRole),
        IDR_CORE_ITEM(DurationMsRole),
        IDR_CORE_ITEM(TimestampMsRole),

        IDR_CORE_ITEM(CameraBookmarkRole),
        IDR_CORE_ITEM(BookmarkTagRole),
        IDR_CORE_ITEM(IsSharedBookmark),
        IDR_CORE_ITEM(UuidRole),

        IDR_CORE_ITEM(TimestampRole),
        IDR_CORE_ITEM(TimestampTextRole),
        IDR_CORE_ITEM(DescriptionTextRole),
        IDR_CORE_ITEM(ResourceListRole),
        IDR_CORE_ITEM(DisplayedResourceListRole),

        IDR_CORE_ITEM(DefaultNotificationRole),
        IDR_CORE_ITEM(ActivateLinkRole),

        IDR_CORE_ITEM(AnalyticsEngineNameRole),
        IDR_CORE_ITEM(HasExternalBestShotRole),
        IDR_CORE_ITEM(DecorationPathRole),
        IDR_CORE_ITEM(AnalyticsAttributesRole),
        IDR_CORE_ITEM(ObjectTrackRole),
        IDR_CORE_ITEM(ObjectTrackIdRole),
        IDR_CORE_ITEM(PreviewStreamSelectionRole),
        IDR_CORE_ITEM(ThumbnailRole),
        IDR_CORE_ITEM(IpAddressRole),

        IDR_CORE_ITEM(PreviewTimeRole),
        IDR_CORE_ITEM(PreviewIdRole),
        IDR_CORE_ITEM(PreviewStateRole),
        IDR_CORE_ITEM(PreviewAspectRatioRole),
        IDR_CORE_ITEM(PreviewTimeMsRole),
        IDR_CORE_ITEM(PreviewHighlightRectRole),
        IDR_CORE_ITEM(ForcePrecisePreviewRole),

        IDR_CORE_ITEM(IsVisibleRole),
        IDR_CORE_ITEM(IsHighlightedRole),

        IDR_CORE_ITEM(ObjectTitleRole),
        IDR_CORE_ITEM(HasTitleImageRole),
        IDR_CORE_ITEM(ObjectTypeIdRole),

        IDR_CORE_ITEM(CameraGroupIdRole),
        IDR_CORE_ITEM(ResourceTreeCustomGroupIdRole),
        IDR_CORE_ITEM(ParentResourceRole),
        IDR_CORE_ITEM(NodeTypeRole),
        IDR_CORE_ITEM(FlattenedRole),
        IDR_CORE_ITEM(ResourceExtraStatusRole),
        IDR_CORE_ITEM(ResourceFlagsRole),
        IDR_CORE_ITEM(ResourceIconKeyRole),
        IDR_CORE_ITEM(ResourceLogInfoRole),
        IDR_CORE_ITEM(ExtraInfoRole),
        IDR_CORE_ITEM(ForceExtraInfoRole),
        IDR_CORE_ITEM(OrganizationFolderIdRole),
        IDR_CORE_ITEM(SiteIdRole),

        IDR_CORE_ITEM(CoreItemDataRoleCount)

#undef IDR_CORE_ITEM
    );
}

static_assert(
    nx::reflect::enumeration::visitAllItems<CoreItemDataRole>(
        [](auto... items)
        {
            // Roles after FirstCoreItemDataRole are numbered consecutively: each must be listed.
            const int listed = (0 + ...
                + int(items.value > FirstCoreItemDataRole && items.value < CoreItemDataRoleCount));
            return listed == CoreItemDataRoleCount - FirstCoreItemDataRole - 1;
        }),
    "Every CoreItemDataRole after FirstCoreItemDataRole must be listed above");

QHash<int, QByteArray> clientCoreRoleNames()
{
    QHash<int, QByteArray> roles;

    roles[ResourceRole] = "previewResource";
    roles[RawResourceRole] = "resource";
    roles[DecorationPathRole] = "decorationPath";
    roles[ResourceNameRole] = "resourceName";
    roles[ResourceStatusRole] = "resourceStatus";
    roles[TimestampMsRole] = "timestampMs";
    roles[TimestampTextRole] = "textTimestamp";
    roles[DescriptionTextRole] = "description";
    roles[DurationMsRole] = "durationMs";
    roles[BookmarkTagRole] = "tags";
    roles[IsSharedBookmark] = "isSharedBookmark";
    roles[DisplayedResourceListRole] = "resourceList";
    roles[ThumbnailRole] = "thumbnail";
    roles[IpAddressRole] = "ipAddress";
    roles[UuidRole] = "uuid";

    roles[PreviewIdRole] = "previewId";
    roles[PreviewTimeRole] = "previewTime";
    roles[PreviewStateRole] = "previewState";
    roles[PreviewAspectRatioRole] = "previewAspectRatio";
    roles[PreviewTimeMsRole] = "previewTimestampMs";
    roles[PreviewHighlightRectRole] = "previewHighlightRect";
    roles[AnalyticsEngineNameRole] = "analyticsEngineName";
    roles[AnalyticsAttributesRole] = "analyticsAttributes";

    roles[IsVisibleRole] = "visible";
    roles[IsHighlightedRole] = "highlighted";

    roles[ObjectTitleRole] = "objectTitle";
    roles[HasTitleImageRole] = "hasTitleImage";

    roles[NodeTypeRole] = "nodeType";
    roles[FlattenedRole] = "flattened";
    roles[ResourceExtraStatusRole] = "resourceExtraStatus";
    roles[ResourceFlagsRole] = "flags";
    roles[ResourceIconKeyRole] = "iconKey";
    roles[ResourceLogInfoRole] = "logInfo";
    roles[ExtraInfoRole] = "extraInfo";
    roles[ForceExtraInfoRole] = "forceExtraInfo";

    return roles;
}

std::string toString(CoreItemDataRole value)
{
    return nx::reflect::enumeration::toString(value);
}

bool fromString(std::string_view str, CoreItemDataRole* value)
{
    return nx::reflect::enumeration::fromString(str, value);
}

} // nx::vms::client::core
