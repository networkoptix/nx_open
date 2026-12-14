// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QMetaType>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>

#include <nx/reflect/json.h>
#include <nx/utils/json/qjson.h>
#include <nx/utils/json/qt_core_types.h>

namespace nx::vms::client::core::jsapi {

/**
 * Registers the type so it can be used directly in JS API methods, alone and in a list.
 */
template<typename Type>
void registerType()
{
    if (QMetaType::hasRegisteredConverterFunction<Type, QVariantMap>())
        return;

    // QWebChannel requires QVariantMap and QVariantList conversions.
    QMetaType::registerConverter<Type, QVariantMap>(
        [](const Type& value)
        {
            const std::string string = nx::reflect::json::serialize(value);
            return QJsonDocument::fromJson(string.c_str()).object().toVariantMap();
        });

    QMetaType::registerConverter<QVariantMap, Type>(
        [](const QVariantMap& value)
        {
            const auto& string =
                QJsonDocument(QJsonObject::fromVariantMap(value)).toJson().toStdString();

            auto [result, _] = nx::reflect::json::deserialize<Type>(string);
            return result;
        });

    QMetaType::registerConverter<QList<Type>, QVariantList>(
        [](const QList<Type>& list)
        {
            QVariantList result;
            for (const auto& item: list)
                result.push_back(QVariant::fromValue(item)); //< QVariantMap conversion.

            return result;
        });

    QMetaType::registerConverter<QVariantList, QList<Type>>(
        [](const QVariantList& list)
        {
            QList<Type> result;
            for (const auto& item: list)
                result.push_back(item.value<Type>()); //< QVariantMap conversion.

            return result;
        });
}

/**
 * Registers the types of the API which is common for all the clients.
 */
NX_VMS_CLIENT_CORE_API void registerTypes();

} // namespace nx::vms::client::core::jsapi
