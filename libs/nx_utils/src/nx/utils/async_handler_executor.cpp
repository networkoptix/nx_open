// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "async_handler_executor.h"

#include <QtCore/QPointer>
#include <QtCore/QThread>

#include <nx/utils/thread_affinity_deleter.h>

#include "async_handler_executor_detail.h"

namespace nx::utils {

void async_handler_executor_detail::DeferredImpl::submit(MoveOnlyFunc<void()>&& handler)
{
    emit execute({
        shared_from_this(), //< extend lifetime until the slot completes
        std::make_shared<MoveOnlyFunc<void()>>(std::move(handler)),
    });
}

void async_handler_executor_detail::DeferredImpl::dispatch(MoveOnlyFunc<void()>&& handler)
{
    if (QThread::currentThread() == thread())
    {
        if (isTargetAlive())
            handler();
        return;
    }

    submit(std::move(handler));
}

bool async_handler_executor_detail::DeferredImpl::isInExecutorThread() const
{
    return QThread::currentThread() == thread();
}

namespace {

class ImmediateImpl:
    public AsyncHandlerExecutor::Impl
{
public:
    void submit(MoveOnlyFunc<void()>&& handler) override
    {
        handler();
    }

    void dispatch(MoveOnlyFunc<void()>&& handler) override { handler(); }
    bool isInExecutorThread() const override { return true; }
};

class ObjectImpl:
    public async_handler_executor_detail::DeferredImpl
{
public:
    explicit ObjectImpl(QObject* object): m_object(object)
    {
        moveToThread(object->thread());
        connect(
            this,
            &DeferredImpl::execute,
            object,
            [](auto arg) { (*arg.handler)(); },
            Qt::QueuedConnection); //< Even on the same thread: submit() never runs it inline.
    }

protected:
    virtual bool isTargetAlive() const override { return !m_object.isNull(); }

private:
    QPointer<QObject> m_object;
};

class ThreadImpl:
    public async_handler_executor_detail::DeferredImpl
{
public:
    explicit ThreadImpl(QThread* thread)
    {
        moveToThread(thread);
        connect(
            this,
            &DeferredImpl::execute,
            this,
            [](auto arg) { (*arg.handler)(); },
            Qt::QueuedConnection); //< Even on the same thread: submit() never runs it inline.
    }
};

} // namespace

AsyncHandlerExecutor::AsyncHandlerExecutor():
    m_impl(std::make_shared<ImmediateImpl>())
{
}

AsyncHandlerExecutor::AsyncHandlerExecutor(QObject* object):
    m_impl(new ObjectImpl(object), ThreadAffinityDeleter{})
{
}

AsyncHandlerExecutor::AsyncHandlerExecutor(QThread* thread):
    m_impl(std::make_shared<ThreadImpl>(thread))
{
}

void AsyncHandlerExecutor::submitImpl(MoveOnlyFunc<void()>&& handler) const
{
    m_impl->submit(std::move(handler));
}

void AsyncHandlerExecutor::dispatch(MoveOnlyFunc<void()> handler) const
{
    m_impl->dispatch(std::move(handler));
}

bool AsyncHandlerExecutor::isInExecutorThread() const
{
    return m_impl->isInExecutorThread();
}

} // namespace nx::utils
