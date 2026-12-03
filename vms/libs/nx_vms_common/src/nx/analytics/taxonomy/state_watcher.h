// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <nx/analytics/taxonomy/abstract_state_watcher.h>
#include <nx/utils/thread/mutex.h>

class QnResourcePool;
class QnResourcePropertyDictionary;

namespace nx::analytics::taxonomy {

class State;
class DescriptorContainer;

class NX_VMS_COMMON_API StateWatcher: public AbstractStateWatcher
{
public:
    StateWatcher(
        DescriptorContainer* taxonomyDescriptorContainer,
        QnResourcePool* resourcePool,
        QnResourcePropertyDictionary* resourcePropertyDictionary,
        QObject* parent = nullptr);

    virtual std::shared_ptr<AbstractState> state() const override;

private:
    nx::vms::api::analytics::Descriptors currentDescriptors() const;

    void at_descriptorsUpdated();

private:
    DescriptorContainer* const m_taxonomyDescriptorContainer;
    QnResourcePool* const m_resourcePool;
    QnResourcePropertyDictionary* const m_resourcePropertyDictionary;
    mutable nx::Mutex m_mutex;
    mutable std::shared_ptr<AbstractState> m_state;
};

} // namespace nx::analytics::taxonomy
