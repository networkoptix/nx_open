// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "field_types.h"

#include <algorithm>

#include <nx/fusion/model_functions.h>
#include <nx/reflect/json.h>
#include <nx/utils/json/json.h>

namespace nx::vms::api::rules {

QN_FUSION_ADAPT_STRUCT(UuidSelection, UuidSelection_Fields)

namespace {

// Fusion adaptation declares a QnFusionBinding template in the current namespace. A nested
// namespace keeps it from clashing with the one declared for UuidSelection above.
namespace detail {

/** UuidSelection with the ids sorted, used for serialization only. */
struct SortedUuidSelection
{
    UuidList ids;
    bool all = false;
};

QN_FUSION_ADAPT_STRUCT(SortedUuidSelection, UuidSelection_Fields)
NX_REFLECTION_INSTRUMENT(SortedUuidSelection, UuidSelection_Fields)

} // namespace detail

detail::SortedUuidSelection sorted(const UuidSelection& selection)
{
    detail::SortedUuidSelection result{.ids = selection.ids.values(), .all = selection.all};
    std::sort(result.ids.begin(), result.ids.end());
    return result;
}

} // namespace

void serialize(QnJsonContext* ctx, const UuidSelection& value, QJsonValue* target)
{
    QnFusion::serialize(ctx, sorted(value), target);
}

bool deserialize(QnJsonContext* ctx, const QJsonValue& value, UuidSelection* target)
{
    return QnFusion::deserialize(ctx, value, target);
}

template<typename SerializationContext>
    requires std::is_member_object_pointer_v<decltype(&SerializationContext::composer)>
void serialize(SerializationContext* context, const UuidSelection& value)
{
    nx::reflect::BasicSerializer::serializeAdl(context, sorted(value));
}

template NX_VMS_API void serialize(nx::reflect::json::SerializationContext*, const UuidSelection&);
template NX_VMS_API void serialize(nx::json::SerializationContext*, const UuidSelection&);
template NX_VMS_API void serialize(
    nx::json::StripDefaultSerializationContext*, const UuidSelection&);

} // namespace nx::vms::api::rules
