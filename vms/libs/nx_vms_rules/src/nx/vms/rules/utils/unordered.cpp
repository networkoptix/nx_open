// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "unordered.h"

#include <algorithm>

#include <nx/fusion/serialization/json_functions.h>
#include <nx/utils/uuid.h>

namespace nx::vms::rules::utils {

UuidSetJsonSerializer::UuidSetJsonSerializer(): QnJsonSerializer(QMetaType::fromType<UuidSet>())
{
}

void UuidSetJsonSerializer::serializeInternal(
    QnJsonContext* ctx, const void* value, QJsonValue* target) const
{
    UuidList sorted = static_cast<const UuidSet*>(value)->values();
    std::sort(sorted.begin(), sorted.end());
    QJson::serialize(ctx, sorted, target);
}

bool UuidSetJsonSerializer::deserializeInternal(
    QnJsonContext* ctx, const QJsonValue& value, void* target) const
{
    return QJson::deserialize(ctx, value, static_cast<UuidSet*>(target));
}

} // namespace nx::vms::rules::utils
