// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <QtCore/QVariantList>

#include <ui/models/organizations_model.h>

namespace nx::vms::client::mobile::test {

/**
 * Organizations model with the organizations set by a test instead of loaded from the cloud.
 */
class OrganizationsModelMock: public core::OrganizationsModel
{
    Q_OBJECT
    using base_type = core::OrganizationsModel;

public:
    explicit OrganizationsModelMock(QObject* parent = nullptr);

    /**
     * Replaces the organizations. An item has `organization` (`Organization`), `structure` (list
     * of `GroupStructure`) and `systems` (list of `SystemInOrganization`), all as JSON. The sites
     * are activated.
     */
    Q_INVOKABLE void setOrganizations(const QVariantList& organizations);

    static void registerQmlType();
};

} // namespace nx::vms::client::mobile::test
