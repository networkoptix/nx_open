// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <algorithm>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include <QtCore/QAbstractItemModel>
#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QStringList>
#include <QtQmlModels/private/qqmltreemodeltotablemodel_p_p.h>
#include <QtTest/QAbstractItemModelTester>
#include <QtTest/QSignalSpy>

#include <nx/vms/client/mobile/models/tree_view_model_adapter.h>

namespace nx::vms::client::mobile::test {

namespace {

using Parents = QList<QPersistentModelIndex>;

/** Tree of named nodes, which moves rows between parents the way the Resource Tree does. */
class TestTreeModel: public QAbstractItemModel
{
public:
    struct Node
    {
        QString name;
        Node* parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;
    };

    Node* root() { return &m_root; }

    Node* add(Node* parent, const QString& name)
    {
        const int row = (int) parent->children.size();
        beginInsertRows(indexOf(parent), row, row);
        parent->children.push_back(std::make_unique<Node>(Node{.name = name, .parent = parent}));
        endInsertRows();
        return parent->children.back().get();
    }

    /** Moves the node to the end of the children of the new parent. */
    void move(Node* node, Node* newParent)
    {
        const int row = rowOf(node);
        const int newRow = (int) newParent->children.size();
        beginMoveRows(indexOf(node->parent), row, row, indexOf(newParent), newRow);
        auto& siblings = node->parent->children;
        auto owned = std::move(siblings[row]);
        siblings.erase(siblings.begin() + row);
        node->parent = newParent;
        newParent->children.push_back(std::move(owned));
        endMoveRows();
    }

    /** Moves the node to the front of its siblings. */
    void moveToFront(Node* node)
    {
        const int row = rowOf(node);
        beginMoveRows(indexOf(node->parent), row, row, indexOf(node->parent), 0);
        auto& siblings = node->parent->children;
        auto owned = std::move(siblings[row]);
        siblings.erase(siblings.begin() + row);
        siblings.insert(siblings.begin(), std::move(owned));
        endMoveRows();
    }

    QModelIndex indexOf(Node* node) const
    {
        return node == &m_root ? QModelIndex() : createIndex(rowOf(node), 0, node);
    }

    virtual QModelIndex index(int row, int column, const QModelIndex& parent) const override
    {
        const auto parentNode = nodeOf(parent);
        if (column != 0 || row < 0 || row >= (int) parentNode->children.size())
            return {};

        return createIndex(row, 0, parentNode->children[row].get());
    }

    virtual QModelIndex parent(const QModelIndex& index) const override
    {
        return index.isValid() ? indexOf(nodeOf(index)->parent) : QModelIndex();
    }

    virtual int rowCount(const QModelIndex& parent) const override
    {
        return parent.column() > 0 ? 0 : (int) nodeOf(parent)->children.size();
    }

    virtual int columnCount(const QModelIndex& /*parent*/) const override { return 1; }

    virtual QVariant data(const QModelIndex& index, int role) const override
    {
        return role == Qt::DisplayRole ? QVariant(nodeOf(index)->name) : QVariant();
    }

private:
    Node* nodeOf(const QModelIndex& index) const
    {
        return index.isValid()
            ? static_cast<Node*>(index.internalPointer())
            : const_cast<Node*>(&m_root);
    }

    int rowOf(Node* node) const
    {
        const auto& siblings = node->parent->children;
        for (int row = 0; row < (int) siblings.size(); ++row)
        {
            if (siblings[row].get() == node)
                return row;
        }
        return -1;
    }

private:
    Node m_root;
};

/** Names of the rows which the view shows. */
QStringList viewRows(const QQmlTreeModelToTableModel& view)
{
    QStringList result;
    for (int row = 0; row < view.rowCount(); ++row)
        result.append(view.data(view.index(row, 0), Qt::DisplayRole).toString());
    return result;
}

/** Whether the view reported that the row may have got or lost its children. */
bool isHasChildrenReported(const QSignalSpy& viewDataChangedSpy, int row)
{
    return std::ranges::any_of(viewDataChangedSpy,
        [row](const QList<QVariant>& arguments)
        {
            const auto roles = arguments.at(2).value<QList<int>>();
            return arguments.at(0).toModelIndex().row() <= row
                && arguments.at(1).toModelIndex().row() >= row
                && (roles.isEmpty() || roles.contains(QQmlTreeModelToTableModel::HasChildrenRole));
        });
}

} // namespace

/** The adapter between the search model of the Resource Tree and the model of QML TreeView. */
class TreeViewModelAdapterTest: public ::testing::Test
{
protected:
    TreeViewModelAdapterTest()
    {
        folder = source.add(source.root(), "Folder");
        site = source.add(folder, "Site");
        secondSite = source.add(folder, "Second site");
        emptyFolder = source.add(source.root(), "Empty folder");
        source.add(source.root(), "Other site");

        proxy.setSourceModel(&source);
        adapter.setSourceModel(&proxy);
        view.setModel(&adapter);
    }

    QModelIndex adapterIndex(TestTreeModel::Node* node) const
    {
        return adapter.mapFromSource(proxy.mapFromSource(source.indexOf(node)));
    }

    int viewRow(const QString& name) const { return viewRows(view).indexOf(name); }

protected:
    TestTreeModel source;
    QSortFilterProxyModel proxy;
    TreeViewModelAdapter adapter;
    QAbstractItemModelTester tester{
        &adapter, QAbstractItemModelTester::FailureReportingMode::Fatal};

    /** What QML TreeView shows. */
    QQmlTreeModelToTableModel view;

    TestTreeModel::Node* folder = nullptr;
    TestTreeModel::Node* site = nullptr;
    TestTreeModel::Node* secondSite = nullptr;
    TestTreeModel::Node* emptyFolder = nullptr;
};

TEST_F(TreeViewModelAdapterTest, moveBetweenParentsIsReportedAsWholeLayoutChange)
{
    QSignalSpy proxyLayoutSpy(&proxy, &QAbstractItemModel::layoutAboutToBeChanged);
    QSignalSpy aboutToBeChangedSpy(&adapter, &QAbstractItemModel::layoutAboutToBeChanged);
    QSignalSpy changedSpy(&adapter, &QAbstractItemModel::layoutChanged);

    source.move(site, source.root());

    // The proxy reports both parents, the Folder first.
    ASSERT_EQ(proxyLayoutSpy.size(), 1);
    const auto proxyParents = proxyLayoutSpy.at(0).at(0).value<Parents>();
    ASSERT_EQ(proxyParents.size(), 2);
    EXPECT_TRUE(proxyParents.at(0).isValid());

    ASSERT_EQ(aboutToBeChangedSpy.size(), 1);
    EXPECT_TRUE(aboutToBeChangedSpy.at(0).at(0).value<Parents>().isEmpty());
    ASSERT_EQ(changedSpy.size(), 1);
    EXPECT_TRUE(changedSpy.at(0).at(0).value<Parents>().isEmpty());
}

TEST_F(TreeViewModelAdapterTest, layoutChangeOfOneParentIsReportedAsIs)
{
    QSignalSpy aboutToBeChangedSpy(&adapter, &QAbstractItemModel::layoutAboutToBeChanged);
    QSignalSpy changedSpy(&adapter, &QAbstractItemModel::layoutChanged);

    source.moveToFront(secondSite);

    const Parents expected{QPersistentModelIndex(adapterIndex(folder))};
    ASSERT_EQ(aboutToBeChangedSpy.size(), 1);
    EXPECT_EQ(aboutToBeChangedSpy.at(0).at(0).value<Parents>(), expected);
    ASSERT_EQ(changedSpy.size(), 1);
    EXPECT_EQ(changedSpy.at(0).at(0).value<Parents>(), expected);
}

TEST_F(TreeViewModelAdapterTest, persistentIndexFollowsMovedRow)
{
    const QPersistentModelIndex siteIndex = adapterIndex(site);
    ASSERT_EQ(siteIndex.data().toString(), "Site");

    source.move(site, source.root());

    EXPECT_TRUE(siteIndex.isValid());
    EXPECT_EQ(siteIndex.data().toString(), "Site");
    EXPECT_FALSE(siteIndex.parent().isValid());
    EXPECT_EQ(adapter.rowCount(), 4);
}

TEST_F(TreeViewModelAdapterTest, viewShowsRowMovedToTopLevel)
{
    view.expand(adapterIndex(folder));

    source.move(site, source.root());

    EXPECT_EQ(viewRows(view),
        QStringList({"Folder", "Second site", "Empty folder", "Other site", "Site"}));
    EXPECT_TRUE(view.testConsistency());
}

TEST_F(TreeViewModelAdapterTest, viewKeepsExpandedRows)
{
    view.expand(adapterIndex(folder));
    source.add(emptyFolder, "Third site");
    view.expand(adapterIndex(emptyFolder));

    source.move(site, source.root());

    EXPECT_TRUE(view.isExpanded(viewRow("Folder")));
    EXPECT_TRUE(view.isExpanded(viewRow("Empty folder")));
    EXPECT_TRUE(viewRows(view).contains("Third site"));
}

TEST_F(TreeViewModelAdapterTest, viewUpdatesParentWhichGetsFirstChild)
{
    view.expand(adapterIndex(folder));
    QSignalSpy dataChangedSpy(&view, &QAbstractItemModel::dataChanged);

    source.move(site, emptyFolder);

    // The collapsed Folder gets its expand arrow.
    const int row = viewRow("Empty folder");
    ASSERT_TRUE(view.hasChildren(row));
    EXPECT_TRUE(isHasChildrenReported(dataChangedSpy, row));
    EXPECT_TRUE(view.testConsistency());
}

TEST_F(TreeViewModelAdapterTest, viewShowsReorderedChildren)
{
    view.expand(adapterIndex(folder));

    source.moveToFront(secondSite);

    EXPECT_EQ(viewRows(view),
        QStringList({"Folder", "Second site", "Site", "Empty folder", "Other site"}));
    EXPECT_TRUE(view.testConsistency());
}

// The bugs which the adapter works around. Once both tests fail, QML TreeView handles such
// changes, and the adapter is not needed anymore.

TEST_F(TreeViewModelAdapterTest, viewWithoutAdapterLosesRowMovedToTopLevel)
{
    QQmlTreeModelToTableModel viewWithoutAdapter;
    viewWithoutAdapter.setModel(&proxy);
    viewWithoutAdapter.expand(proxy.mapFromSource(source.indexOf(folder)));

    source.move(site, source.root());

    EXPECT_FALSE(viewRows(viewWithoutAdapter).contains("Site"));
}

TEST_F(TreeViewModelAdapterTest, viewWithoutAdapterDoesNotUpdateParentWhichGetsFirstChild)
{
    QQmlTreeModelToTableModel viewWithoutAdapter;
    viewWithoutAdapter.setModel(&proxy);
    viewWithoutAdapter.expand(proxy.mapFromSource(source.indexOf(folder)));
    QSignalSpy dataChangedSpy(&viewWithoutAdapter, &QAbstractItemModel::dataChanged);

    source.move(site, emptyFolder);

    // The collapsed Folder gets no expand arrow.
    const int row = viewRows(viewWithoutAdapter).indexOf("Empty folder");
    ASSERT_GE(row, 0);
    EXPECT_FALSE(isHasChildrenReported(dataChangedSpy, row));
}

} // namespace nx::vms::client::mobile::test
