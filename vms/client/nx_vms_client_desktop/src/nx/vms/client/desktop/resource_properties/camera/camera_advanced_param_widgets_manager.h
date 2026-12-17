// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#pragma once

#include <optional>

#include <QtWidgets/QLabel>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QTreeWidget>

#include <core/resource/camera_advanced_param.h>
#include <nx/utils/scoped_connections.h>

namespace nx::vms::client::desktop {

class AbstractCameraAdvancedParamWidget;

class CameraAdvancedParamWidgetsManager: public QObject
{
    Q_OBJECT

public:
    explicit CameraAdvancedParamWidgetsManager(
        QTreeWidget* groupWidget,
        QStackedWidget* contentsWidget,
        QObject* parent = nullptr);

    void resetManifest(const QnCameraAdvancedParams& manifest);

    /**
     * @param params List of new parameter values.
     * @param packetMode If true then all the parameter widgets will be disabled and reenabled
     *    back only if the parameter is in the params list. Otherwise only parameter values will
     *    be updated.
     *
     *    This parameter is needed for some cameras that include/exclude some parameter
     *    values in the response depending on the other parameter states. Some cameras also
     *    permit to change some parameters only if their dependencies are in a certain state.
     *    Those parameters can implicitly change their values or implicitly become
     *    enabled/disabled. Because of that, the Server has to send all the values of all the
     *    parameters regardless of the parameter requested to change.
     *
     *    It's a pretty expensive operation, so it's enabled only for certain cameras. Packet mode
     *    is quite similar to the `resync` property of QnCameraAdvancedParameter, the difference
     *    is `resync` is applied to particular parameters and requires additional request to the
     *    server while packet mode implies that the server always sends all the parameter values
     *    in a response to the save request, so parameters that are absent in the response must be
     *    considered disabled.
     */
    void loadValues(const QnCameraAdvancedParamValueList &params, bool packetMode = false);
    std::optional<QString> parameterValue(const QString& parameterId) const;

    enum class ParameterVisibility
    {
        showAll,
        showOfflineOnly
    };

    void updateParametersVisibility(ParameterVisibility visibility);

    void clear();

signals:
    void paramValueChanged(const QString &id, const QString &value);

private:
    void showGroupPage(const QTreeWidgetItem* item);

    /**
     * Selects the group that was selected before the manifest reset if it is still there and
     * visible. Otherwise (most groups are hidden while the camera is offline) keeps the current
     * group if it is visible, or selects the first visible one, which becomes the selected group.
     */
    void updateSelectedGroup();

    /** Check if group has at least one valid value. */
    bool hasValidValues(const QnCameraAdvancedParamGroup &group) const;

    void createGroupWidgets(
        const QnCameraAdvancedParamGroup& group,
        QTreeWidgetItem* parentItem = nullptr,
        bool* availableInOffline = nullptr);
    QWidget* createContentsPage(
        const QString& name, const std::vector<QnCameraAdvancedParameter>& params);
    QWidget* createWidgetsForPage(
        const QString& name, const std::vector<QnCameraAdvancedParameter>& params);
    void setUpDependenciesForPage(const std::vector<QnCameraAdvancedParameter>& params);
    void runAllHandlerChains();

    using DependencyHandler = std::function<bool()>;
    using HandlerChains = std::map<
        QnCameraAdvancedParameterDependency::DependencyType,
        std::vector<std::function<bool()>>>;

    using HandlerChainLauncher = std::function<void()>;

    DependencyHandler makeDependencyHandler(
        const QnCameraAdvancedParameterDependency& dependency,
        const QnCameraAdvancedParameter& parameter) const;

    HandlerChainLauncher makeHandlerChainLauncher(const HandlerChains& handlerChains) const;

    void setLabelText(
        QLabel* label,
        const QnCameraAdvancedParameter& parameter,
        const QString& range) const;

private:
    QTreeWidget* m_groupWidget;
    QStackedWidget* m_contentsWidget;
    QHash<QString, AbstractCameraAdvancedParamWidget*> m_paramWidgetsById;
    QHash<QString, QWidget*> m_paramLabelsById;
    QMap<QString, QVector<std::function<void()>>> m_handlerChains;
    QHash<QString, QnCameraAdvancedParameter> m_parametersById;
    QSet<QTreeWidgetItem*> m_itemsAvailableInOffline;
    nx::utils::ScopedConnections m_handlerChainConnections;

    /** Group names from the top level down to the last selected group, kept across resets. */
    QStringList m_selectedGroupPath;
};

} // namespace nx::vms::client::desktop
