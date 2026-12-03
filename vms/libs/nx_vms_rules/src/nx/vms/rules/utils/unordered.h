// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/fusion/serialization/json.h>

namespace nx::vms::rules::utils {

/**
 * Serializes UuidSet as a sorted JSON array. QSet iteration order depends on the QHash seed,
 * which is random for each process, so the default serializer gives a different order after each
 * restart and changes the API ETags computed from the JSON.
 */
class UuidSetJsonSerializer: public QnJsonSerializer
{
public:
    UuidSetJsonSerializer();

protected:
    virtual void serializeInternal(
        QnJsonContext* ctx, const void* value, QJsonValue* target) const override;

    virtual bool deserializeInternal(
        QnJsonContext* ctx, const QJsonValue& value, void* target) const override;
};

} // namespace nx::vms::rules::utils
