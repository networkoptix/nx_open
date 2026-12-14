// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <common/common_globals.h>

#include "resources_structures.h"

namespace nx::vms::client::core::jsapi::detail {

/**
 * Checks if a resource with the specified type may have media stream (at least theoretically).
 */
NX_VMS_CLIENT_CORE_API bool hasMediaStream(const ResourceType type);

NX_VMS_CLIENT_CORE_API ResourceType resourceType(const QnResourcePtr& resource);

/**
 * Checks if resource is currently supported and the user has required permissions.
 */
bool isResourceAvailable(const QnResourcePtr& resource);

/**
 * Checks if the user has all the specified permissions for the resource.
 */
bool hasPermissions(const QnResourcePtr& resource, Qn::Permissions permissions);

NX_VMS_CLIENT_CORE_API QnResourcePtr getResourceIfAvailable(const ResourceUniqueId& resourceId);

} // namespace nx::vms::client::core::jsapi::detail
