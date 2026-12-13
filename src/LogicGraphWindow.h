#pragma once

#include "core/BlueprintClipboard.h"
#include "core/BlueprintSearch.h"

#include <QtNodes/Definitions>

#include <UnigineCallback.h>

#include <QByteArray>
#include <QLabel>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>
#include <optional>
#include <vector>

class QAction;
class QComboBox;
class QProcess;
class QShortcut;
class QSplitter;
class QTabBar;
class QTimer;
class QToolButton;

namespace LogicGraph
{

namespace Editor
{
class BlueprintDebugServer;
class BlueprintGraphModel;
class BlueprintGraphicsScene;
class BlueprintSearchPanel;
class CompileOutputPanel;
class DetailsPanel;
class MyBlueprintPanel;
struct DebugInstanceInfo;
}

class LogicGraphView;
class NodePaletteWidget;

class LogicGraphWindow final : public QWidget
{
	Q_OBJECT

public:
	explicit LogicGraphWindow(QWidget *parent = nullptr);
	~LogicGraphWindow() override;

public Q_SLOTS:
	void onNewGraph();
	void onCreateNewGraphAsset();
	void onOpenGraph();
	void onSaveGraph();
	void onSaveGraphAs();
	void onFitView();
	void onAutoLayout();
	void onSpawnDemoBlueprint();
	void onCompileBlueprint();
	void onAttachToSelectedNodes();
	void onOpenSelectedEditorAsset();
	void onReloadCatalogs();
	void onIndexProjectCSharp();
	void onAddCommentBox();

	void onSpawnNodeAtCenter(const QString &descriptorId);
	void onNodeTypeDropped(const QString &descriptorId, const QPointF &scenePos);
	void onVariableDropped(const QString &variableId, const QPointF &scenePos);
	void onFunctionDropped(const QString &graphId, const QPointF &scenePos);
	void onEventDispatcherDropped(const QString &dispatcherId, const QPointF &scenePos);
	void onVariableDoubleClicked(const QString &variableId);
	void onEventDispatcherDoubleClicked(const QString &dispatcherId);
	void onDraftConnectionDropped(
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex,
		const QPointF &scenePos,
		const QPoint &globalPos);
	void onCSharpFilesDropped(const QStringList &filePaths, const QPointF &scenePos);
	void onScriptDoubleClicked(const QString &scriptFilePath);
	void onGraphFileDropped(const QString &filePath);
	void onDiagnosticActivated(const QString &graphId, QtNodes::NodeId nodeId);
	void onSwitchActiveGraph(const QString &graphId);
	void onConnectionDoubleClicked(QtNodes::ConnectionId const &connectionId, const QPointF &scenePos);
	void onDuplicateSelectedNodes();
	void onCopySelected();
	void onCutSelected();
	void onPasteClipboard();
	void onDeleteSelected();
	void onFrameSelectionOrFit();
	void onOpenFindInBlueprint();
	void onFindVariableReferences(const QString &variableId);
	void onFindFunctionReferences(const QString &graphId);
	void onFindEventDispatcherReferences(const QString &dispatcherId);
	void onSearchMatchActivated(const QString &graphId, LogicGraph::Core::SearchTargetKind kind, quint64 targetId);
	void onCollapseSelectionToFunction();
	void onToggleBreakpointSelected();
	void onClearAllBreakpoints();
	void onDebugContinue();
	void onDebugStep();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	enum class NodeAlignMode
	{
		Left,
		Right,
		Top,
		Bottom
	};

	void onAlignSelectedNodes(NodeAlignMode mode);
	void onDistributeSelectedNodes(bool horizontal);
	bool canCollapseCurrentSelection() const;
	bool canToggleBreakpointOnSelection() const;
	void syncBreakpointsToDebugServer();
	void refreshDebugUiState();
	void onDebugExecutionTraced(
		const QString &className,
		qint64 instanceId,
		const QString &graphId,
		quint64 fromNodeId,
		const QString &fromPinId,
		quint64 toNodeId,
		const QString &toPinId);
	void onDebugExecutionPaused(const Editor::DebugInstanceInfo &info);
	void onDebugExecutionResumed(const QString &className, qint64 instanceId);
	void onPasteClipboardAt(const QPointF &sceneAnchor, bool exactAnchor);
	void onSelectionContextMenu(const QPointF &scenePos, const QPoint &globalPos);
	bool hasValidClipboardPayload() const;
	std::optional<Core::ClipboardPayload> readClipboardPayload(QByteArray *rawOut = nullptr) const;
	void writeClipboardPayload(const Core::ClipboardPayload &payload);
	void rebuildGraphTabs();
	bool saveToFile(const QString &filePath);
	bool loadFromFile(const QString &filePath);
	bool confirmDiscardChanges();
	void markDirty(bool dirty);
	void updateWindowTitle();
	void updateSceneSelectionActions();
	void setSearchPanelVisible(bool visible);
	void setOutputLogVisible(bool visible);
	void updateLogToggleText();
	void tryCompletePendingAttach();
	void clearPendingAttach();
	QString defaultGraphsDirectory() const;
	QString resolvedProjectDataDir() const;
	QStringList discoverCatalogDirectories() const;
	void spawnVariableAccessMenu(const QString &variableId, const QPointF &scenePos, const QPoint &globalPos);
	void spawnEventDispatcherMenu(const QString &dispatcherId, const QPointF &scenePos, const QPoint &globalPos);
	void updateStatusBar();
	void updateZoomLabel(double scale);

	std::unique_ptr<Editor::BlueprintGraphModel> m_graphModel;
	std::unique_ptr<Editor::BlueprintDebugServer> m_debugServer;
	Editor::BlueprintGraphicsScene *m_scene = nullptr;
	Editor::MyBlueprintPanel *m_myBlueprint = nullptr;
	NodePaletteWidget *m_palette = nullptr;
	Editor::DetailsPanel *m_detailsPanel = nullptr;
	Editor::BlueprintSearchPanel *m_searchPanel = nullptr;
	Editor::CompileOutputPanel *m_compileOutput = nullptr;
	QSplitter *m_centerSplitter = nullptr;
	QTabBar *m_graphTabs = nullptr;
	LogicGraphView *m_view = nullptr;
	QWidget *m_leftSidebar = nullptr;
	QLabel *m_statusLabel = nullptr;
	QLabel *m_zoomLabel = nullptr;
	QAction *m_attachAction = nullptr;
	QAction *m_openSelectedAssetAction = nullptr;
	QAction *m_debugModeAction = nullptr;
	QAction *m_debugContinueAction = nullptr;
	QAction *m_debugStepAction = nullptr;
	QAction *m_debugInstanceComboAction = nullptr;
	QComboBox *m_debugInstanceCombo = nullptr;
	QToolButton *m_debugStatusBtn = nullptr;
	QShortcut *m_debugContinueShortcut = nullptr;
	QShortcut *m_debugStepShortcut = nullptr;
	QTimer *m_debugRepaintTimer = nullptr;
	qint64 m_debugFilterInstanceId = 0;
	QAction *m_searchViewAction = nullptr;
	QAction *m_outputLogViewAction = nullptr;
	QToolButton *m_findToggleBtn = nullptr;
	QToolButton *m_logToggleBtn = nullptr;
	QProcess *m_indexerProcess = nullptr;
	QTimer *m_pendingAttachTimeout = nullptr;
	QString m_currentFilePath;
	QString m_lastCompiledCsVirtualPath;
	QString m_pendingAttachClassName;
	QString m_pendingAttachCsVirtualPath;
	std::vector<int> m_pendingAttachNodeIds;
	bool m_dirty = false;
	bool m_forceDirtyUntilSave = false;
	bool m_suppressDirtyTracking = false;
	QByteArray m_lastPasteRaw;
	QPointF m_lastPasteAnchor;
	int m_consecutivePasteCount = 0;
	Unigine::EventConnections m_unigineConnections;
};

} // namespace LogicGraph
