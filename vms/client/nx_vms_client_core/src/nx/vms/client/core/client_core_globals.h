// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QHash>
#include <QtCore/QInternal>

#include <string_view>

#include <nx/reflect/enum_instrument.h>

namespace nx::vms::client::core {

enum CoreItemDataRole
{
    // Item-based roles. Values should not be changed since we rely on its values in integrations.
    /** Zoom window. Value of type QRectF. */
    ItemZoomRectRole = 292,

    FirstCoreItemDataRole = 10000, //< Initial big enough value to avoid intersections with others.

    TimestampRole,                  /**< Role for timestamp in microseconds since epoch (std::chrono::microseconds). */
    ResourceNameRole,               /**< Role for resource name. Value of type QString. */
    ResourceRole,                   /**< Role for QnResourcePtr. */
    RawResourceRole,                /**< Role for QnResource*. */
    ResourceListRole,               /**< Resource list (QnResourceList). */
    LayoutResourceRole,             /**< Role for QnLayoutResourcePtr. */
    MediaServerResourceRole,        /**< Role for QnMediaServerResourcePtr. */
    ResourceStatusRole,             /**< Role for resource status. Value of type int (nx::vms::api::ResourceStatus). */

    DescriptionTextRole,            /**< Role for generic description text (QString). */
    TimestampTextRole,              /**< Role for timestamp text (QString). */
    DisplayedResourceListRole,      /**< Resource list displayed in a Right Panel tile (QnResourceList or QStringList). */
    TimestampMsRole,                /**< Role for some timestamp, in milliseconds since epoch (qint64). */
    UuidRole,                       /**< Role for target uuid. Used in LoadVideowallMatrixAction. */
    DurationRole,                   /**< Role for duration in microseconds (std::chrono::microseconds). */
    DurationMsRole,                 /**< Role for duration in milliseconds (qint64). */

    CameraBookmarkRole,             /**< Role for the selected camera bookmark (if any). Used in Edit/RemoveBookmarkAction */
    BookmarkTagRole,                /**< Role for bookmark tag. Used in OpenBookmarksSearchAction */
    IsSharedBookmark,               /**< Role shows if bookmark is shared now. */
    AnalyticsEngineNameRole,        /**< Role for related analytics engine name. (QString) */

    HasExternalBestShotRole,        /**< Whether object detection track has an external best shot image (bool). */

    /**
     * Model notification roles. Do not necessarily pass any data but implement item-related
     * view-to-model notifications via setData which can be proxied.
     */
    DefaultNotificationRole,        /**< Role to perform default item action (no data). */
    ActivateLinkRole,               /**< Role to parse and follow hyperlink (QString). */
    DecorationPathRole,             /**< Role for icon path (QString). */
    AnalyticsAttributesRole,        /**< Role for analytics attribute lists (QList<nx::vms::client::desktop::analytics::Attribute>). */
    ObjectTrackRole,                /**< Role for analytics object track (analytics::db::ObjectTrack). */
    /** Role for analytics object track id (nx::Uuid). */
    ObjectTrackIdRole,
    PreviewStreamSelectionRole,     /**< Role for camera preview stream (ImageRequest::StreamSelectionMode). */

    IpAddressRole,                  /**< Role for ip address. Value of type QUrl. */
    ThumbnailRole,                  /**< Role for thumbnail. Value of type QUrl. */

    PreviewIdRole,
    PreviewTimeRole,                /**< Role for camera preview time in microseconds since epoch (std::chrono::microseconds). */
    PreviewStateRole,
    PreviewAspectRatioRole,
    PreviewTimeMsRole,
    PreviewHighlightRectRole,
    ForcePrecisePreviewRole,        /**< Role for forcing precise preview frame (bool). */

    IsVisibleRole,
    IsHighlightedRole,

    ObjectTitleRole,                /** Role for analytics object title (QString). */
    HasTitleImageRole,              /** Role for analytics object title image presence (bool). */
    ObjectTypeIdRole,

    /* Tree-based. */
    CameraGroupIdRole,              /**< Role for camera group ID, related to recorders and multisensor cameras (QString). */
    ResourceTreeCustomGroupIdRole,  /**< Role for user defined group ID, used for the custom cameras grouping within Resource Tree (QString). */
    ParentResourceRole,             /**< Role for parent resource if such exists (QnResourcePtr). */
    NodeTypeRole,                   /**< Role for node type, see <tt>ResourceTree::NodeType</tt>. */
    FlattenedRole,                  /**< Role for node-controlled flattening control in the resource tree (bool). See FlatteningGroupEntity for the details. */
    ResourceExtraStatusRole,        /**< Custom resource status (recording, buggy, etc). Value of ResourceExtraStatus. */
    ResourceFlagsRole,              /**< Role for resource flags. Value of type int (Qn::ResourceFlags). */
    ResourceIconKeyRole,            /**< Role for resource custom icon key. Value of type int. */
    ResourceLogInfoRole,            /**< Role for extended string description of resource from resource tree. (QString) */
    ExtraInfoRole,                  /**< Role for extra resource information in the tree (QString). */
    ForceExtraInfoRole,             /**< Role for forcing extra resource information in the tree (bool). */
    /** Id of the Organization Folder of the node (QString). */
    OrganizationFolderIdRole,
    // TODO: #esobolev Merge with Qn::CloudSystemIdRole of the desktop client.
    /** Id of the Site of the node (QString). */
    SiteIdRole,

    CoreItemDataRoleCount,
};

//** Returns role id to text name mapping for the some roles. */
NX_VMS_CLIENT_CORE_API QHash<int, QByteArray> clientCoreRoleNames();

std::string toString(CoreItemDataRole value);
bool fromString(std::string_view str, CoreItemDataRole* value);

NX_REFLECTION_ENUM_CLASS(ThumbnailStatus,
    Invalid,
    Loading,
    Loaded,
    NoData,
    Refreshing
    )

enum class CellSpacing
{
    None,
    Small,
    Medium,
    Large
};

} // nx::vms::client::core
