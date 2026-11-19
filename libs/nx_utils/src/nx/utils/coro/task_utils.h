// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <functional>
#include <memory>

#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QMetaMethod>
#include <QtCore/QMetaObject>
#include <QtCore/QMetaProperty>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QVariant>

#include <nx/utils/async_handler_executor.h>
#include <nx/utils/log/assert.h>

#include "task.h"

namespace nx::coro {

/**
 * Completes with the property value once `condition` holds, or set_stopped if the object is null
 * or destroyed first. `condition` runs on the object's thread.
 */
[[nodiscard]] inline auto whenProperty(
    QObject* object, const char* propertyName, std::function<bool(const QVariant&)> condition)
{
    // Context of the connections; a child of the watched object, removed when the wait ends.
    auto listener = std::make_shared<QPointer<QObject>>();
    const auto stopListening = [listener]()
    {
        if (QObject* context = *listener)
        {
            if (QObject* watched = context->parent())
                watched->disconnect(context);
            context->setParent(nullptr);
            context->deleteLater(); //< Not `delete`: this may run in one of its slots.
        }
    };

    // Without an object, the inline executor lets `initiate` complete with set_stopped.
    return makeCallbackSender<QVariant>(
        object ? nx::utils::AsyncHandlerExecutor(object) : nx::utils::AsyncHandlerExecutor(),
        [object = QPointer(object),
            propertyName = QByteArray(propertyName), //< `initiate` may run after this returns.
            condition = std::move(condition),
            listener,
            stopListening](const auto& completer)
        {
            if (!object)
                return completer.setStopped();

            const int index = object->metaObject()->indexOfProperty(propertyName.constData());
            if (!NX_ASSERT(index >= 0, "Property \"%1\" not found", propertyName))
                return completer.setStopped();

            const auto property = object->metaObject()->property(index);
            if (!NX_ASSERT(property.hasNotifySignal(),
                    "Property \"%1\" must have notify signal",
                    propertyName))
            {
                return completer.setStopped();
            }

            if (auto value = property.read(object); condition(value))
                return completer(std::move(value));

            *listener = new QObject(object);

            QMetaObject::connect(object,
                property.notifySignal(),
                *listener,
                [object = object.get(), property, condition, completer, stopListening]()
                {
                    auto value = property.read(object);
                    if (!condition(value))
                        return;

                    stopListening();
                    completer(std::move(value));
                });

            QObject::connect(
                object, &QObject::destroyed, *listener, [completer]() { completer.setStopped(); });
        },
        [stopListening](const auto& completer) noexcept
        {
            stopListening();
            completer.setStopped();
        });
}

/**
 * Completes after `duration` on the application's thread, whose event loop runs the timer; a
 * non-positive duration completes at once, on the calling thread. Without an application, it
 * asserts and completes with set_stopped. On stop, completes with set_stopped at once on the
 * stopping thread; the Qt timer still fires later and does nothing.
 */
template<typename Duration>
[[nodiscard]] auto qtTimer(Duration duration)
{
    return makeCallbackSender<>(
        [duration](const auto& completer)
        {
            if (duration.count() <= 0)
                return completer();

            if (!NX_ASSERT(qApp, "qtTimer() needs a QCoreApplication"))
                return completer.setStopped();

            QTimer::singleShot(duration, qApp, [completer]() { completer(); });
        });
}

/**
 * Continues the coroutine on the executor's thread, after the calls already queued there. One
 * stopped before it gets there unwinds on the thread requesting the stop, without waiting for the
 * executor's thread. Completes with set_stopped if the executor's target is gone.
 */
[[nodiscard]] inline Task<> resumeOn(nx::utils::AsyncHandlerExecutor executor)
{
    // The hop has no executor: a completion racing `initiate` or a stop is delivered on their
    // thread. It then hops again, which a stop requested meanwhile ends.
    do
    {
        co_await makeCallbackSender<>([executor](const auto& completer)
            { executor.submit([completer]() { completer(); }); });
    } while (!executor.isInExecutorThread());
}

} // namespace nx::coro
