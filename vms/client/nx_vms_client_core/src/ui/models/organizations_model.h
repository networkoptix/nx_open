// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <chrono>

#include <QtCore/QAbstractItemModel>
#include <QtCore/QAbstractProxyModel>
#include <QtCore/QCollator>
#include <QtCore/QSortFilterProxyModel>

#include <nx/utils/impl_ptr.h>
#include <nx/utils/scoped_model_operations.h>
#include <nx/utils/uuid.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/core/utils/persistent_index_watcher.h>
#include <ui/models/systems_model.h>

class AbstractSystemsController;
class QnSystemsModelPrivate;

namespace nx::vms::client::core {

struct ChannelPartnerList;
struct OrganizationList;
struct GroupStructure;
struct SystemInOrganization;

/**
 * This model unifies organizations for a single channel partner (with systems and folder
 * structure) and non-SaaS systems in a tree, making its content viewable via a QML tree and
 * searchable through LinearizationListModel.
 * This model doesn't properly track row changes in persistent indexes when source model's layout
 * is changed or rows are moved.
 */
class NX_VMS_CLIENT_CORE_API OrganizationsModel: public ScopedModelOperations<QAbstractItemModel>
{
    Q_OBJECT

    using base_type = ScopedModelOperations<QAbstractItemModel>;

public:
    enum RoleId
    {
        FirstRole = QnSystemsModel::RolesCount,

        IdRole,
        TypeRole,
        SystemCountRole,
        SectionRole,
        IsLoadingRole,
        IsFromSitesRole,
        IsAccessibleThroughOrgRole,
        IsAccessDeniedRole,
        IsAdministratorRole,
        PathFromRootRole,
        TabSectionRole,
        HasExpandableChildrenRole,
        CanLogInToOrgRole,

        RolesCount
    };

    enum NodeType
    {
        None,
        ChannelPartner,
        Organization,
        Folder,
        System,
        SitesNode,
    };
    Q_ENUM(NodeType)

    enum TabSection
    {
        ChannelPartnersTab = 0,
        OrganizationsTab = 1,
        SitesTab = 2,
    };
    Q_ENUM(TabSection)

    Q_PROPERTY(CloudStatusWatcher* statusWatcher
        READ statusWatcher
        WRITE setStatusWatcher
        NOTIFY statusWatcherChanged);

    Q_PROPERTY(QAbstractItemModel* systemsModel
        READ systemsModel
        WRITE setSystemsModel
        NOTIFY systemsModelChanged)
    Q_PROPERTY(QModelIndex sitesRoot
        READ sitesRoot
        NOTIFY sitesRootChanged)

    Q_PROPERTY(bool topLevelLoading
        READ topLevelLoading
        NOTIFY topLevelLoadingChanged)

    Q_PROPERTY(bool firstLoadAttemptFinished
        READ firstLoadAttemptFinished
        NOTIFY firstLoadAttemptFinishedChanged)

    Q_PROPERTY(bool hasChannelPartners
        READ hasChannelPartners
        NOTIFY hasChannelPartnersChanged)

    Q_PROPERTY(bool hasOrganizations
        READ hasOrganizations
        NOTIFY hasOrganizationsChanged)

public:
    OrganizationsModel(QObject* parent = nullptr);
    virtual ~OrganizationsModel();

    Q_INVOKABLE QModelIndex indexFromNodeId(nx::Uuid id) const;
    Q_INVOKABLE QModelIndex indexFromSystemId(const QString& id) const;

public:
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &index) const override;

    bool hasChildren(const QModelIndex &parent = QModelIndex()) const override;
    Q_INVOKABLE QStringList childSystemIds(const QModelIndex& parent = QModelIndex()) const;
    Q_INVOKABLE bool hasFolders(const QModelIndex& parent = QModelIndex()) const;
    Q_INVOKABLE bool isPartOf(const QModelIndex& index, const QModelIndex& parent) const;

    CloudStatusWatcher* statusWatcher() const;
    void setStatusWatcher(CloudStatusWatcher* statusWatcher);

    /** How long polling waits before retrying a failed load. Used from the next wait on. */
    void setErrorRetryDelay(std::chrono::milliseconds delay);

    QAbstractItemModel* systemsModel() const;
    void setSystemsModel(QAbstractItemModel* systemsModel);

    QModelIndex sitesRoot() const;

    bool topLevelLoading() const;
    bool firstLoadAttemptFinished() const;
    bool hasChannelPartners() const;
    bool hasOrganizations() const;

    void setChannelPartners(const ChannelPartnerList& data);
    void setOrganizations(const OrganizationList& data, nx::Uuid parentId);
    void setChannelPartnersAndOrganizations(
        const ChannelPartnerList& channelPartners, const OrganizationList& organizations);

    void setOrgStructure(nx::Uuid orgId, const std::vector<GroupStructure>& data);

    /**
     * Sites which are neither activated nor pending in the systems model are skipped, so the
     * systems model must be set and up to date before this call.
     */
    void setOrgSystems(nx::Uuid orgId, const std::vector<SystemInOrganization>& data);

signals:
    void statusWatcherChanged();
    void systemsModelChanged();
    void sitesRootChanged();
    void topLevelLoadingChanged();
    void firstLoadAttemptFinishedChanged();
    void hasChannelPartnersChanged();
    void hasOrganizationsChanged();
    void foldersChanged(const QModelIndex& orgIndex);
    void fullTreeLoaded();
    void channelPartnerLost(const QModelIndex& index);
    void organizationLost(const QModelIndex& index);

private:
    struct Private;
    nx::utils::ImplPtr<Private> d;
};

// Simple sorting proxy for organizations tree - sorts folders by name using natural sorting.
class NX_VMS_CLIENT_CORE_API OrganizationsSortModel: public QSortFilterProxyModel
{
    Q_OBJECT
    using base_type = QSortFilterProxyModel;

public:
    OrganizationsSortModel(QObject* parent = nullptr);

protected:
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

private:
    QCollator m_collator;
};

// Hides 'SitesNode' root node and places its children last, optionally hiding SaaS systems.
class NX_VMS_CLIENT_CORE_API OrganizationsFilterModel: public QSortFilterProxyModel
{
    Q_OBJECT

    using base_type = QSortFilterProxyModel;

    Q_PROPERTY(bool hideOrgSystemsFromSites
        READ hideOrgSystemsFromSites
        WRITE setHideOrgSystemsFromSites
        NOTIFY hideOrgSystemsFromSitesChanged)

    Q_PROPERTY(QList<OrganizationsModel::NodeType> showOnly
        READ showOnly
        WRITE setShowOnly
        NOTIFY showOnlyChanged)

    Q_PROPERTY(QModelIndex currentRoot
        READ currentRoot
        WRITE setCurrentRoot
        NOTIFY currentRootChanged);

    Q_PROPERTY(nx::vms::client::core::OrganizationsModel::TabSection currentTab
        READ currentTab
        WRITE setCurrentTab
        NOTIFY currentTabChanged);

    Q_PROPERTY(int partnerCount READ partnerCount NOTIFY partnerCountChanged)
    Q_PROPERTY(int organizationCount READ organizationCount NOTIFY organizationCountChanged)
    Q_PROPERTY(int siteCount READ siteCount NOTIFY siteCountChanged)

public:
    OrganizationsFilterModel(QObject* parent = nullptr);
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const;

    bool hideOrgSystemsFromSites() const { return m_hideOrgSystemsFromSites; }
    void setHideOrgSystemsFromSites(bool value);

    void setShowOnly(const QList<OrganizationsModel::NodeType>& types);
    QList<OrganizationsModel::NodeType> showOnly() const { return m_showOnly.values(); }

    void setCurrentRoot(const QModelIndex& index);
    QModelIndex currentRoot() const;

    void setCurrentTab(OrganizationsModel::TabSection value);
    OrganizationsModel::TabSection currentTab() const;

    virtual QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    int partnerCount() const { return m_partnerCount; }
    int organizationCount() const { return m_organizationCount; }
    int siteCount() const { return m_siteCount; }

signals:
    void hideOrgSystemsFromSitesChanged();
    void showOnlyChanged();
    void currentRootChanged();
    void currentTabChanged();
    void partnerCountChanged();
    void organizationCountChanged();
    void siteCountChanged();

private:
    bool isInCurrentRoot(const QModelIndex& index) const;
    void sectionInfo(const QModelIndex& index, bool& otherResults, bool& addPlaceholder) const;
    void updateSummary();

private:
    bool m_hideOrgSystemsFromSites = false;
    QSet<OrganizationsModel::NodeType> m_showOnly;
    QPersistentModelIndex m_currentRoot;
    OrganizationsModel::TabSection m_currentTab = OrganizationsModel::SitesTab;
    std::unique_ptr<PersistentIndexWatcher> m_currentRootWatcher;
    int m_partnerCount{};
    int m_organizationCount{};
    int m_siteCount{};
    QCollator m_collator;
};

} // namespace nx::vms::client::core
