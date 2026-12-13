#pragma once

#include <QtNodes/Definitions>

#include <QLabel>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

class QProcess;
class QTabBar;

namespace LogicGraph
{

namespace Editor
{
class BlueprintGraphModel;
class BlueprintGraphicsScene;
class CompileOutputPanel;
class DetailsPanel;
class MyBlueprintPanel;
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
	void onOpenGraph();
	void onSaveGraph();
	void onSaveGraphAs();
	void onFitView();
	void onAutoLayout();
	void onSpawnDemoBlueprint();
	void onCompileBlueprint();
	void onReloadCatalogs();
	void onIndexProjectCSharp();
	void onAddCommentBox();

	void onSpawnNodeAtCenter(const QString &descriptorId);
	void onNodeTypeDropped(const QString &descriptorId, const QPointF &scenePos);
	void onVariableDropped(const QString &variableId, const QPointF &scenePos);
	void onFunctionDropped(const QString &graphId, const QPointF &scenePos);
	void onVariableDoubleClicked(const QString &variableId);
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
	void onFrameSelectionOrFit();

private:
	void rebuildGraphTabs();
	bool saveToFile(const QString &filePath);
	bool loadFromFile(const QString &filePath);
	QString defaultGraphsDirectory() const;
	QString resolvedProjectDataDir() const;
	QStringList discoverCatalogDirectories() const;
	void spawnVariableAccessMenu(const QString &variableId, const QPointF &scenePos, const QPoint &globalPos);
	void updateStatusBar();
	void updateZoomLabel(double scale);

	std::unique_ptr<Editor::BlueprintGraphModel> m_graphModel;
	Editor::BlueprintGraphicsScene *m_scene = nullptr;
	Editor::MyBlueprintPanel *m_myBlueprint = nullptr;
	NodePaletteWidget *m_palette = nullptr;
	Editor::DetailsPanel *m_detailsPanel = nullptr;
	Editor::CompileOutputPanel *m_compileOutput = nullptr;
	QTabBar *m_graphTabs = nullptr;
	LogicGraphView *m_view = nullptr;
	QWidget *m_leftSidebar = nullptr;
	QLabel *m_statusLabel = nullptr;
	QLabel *m_zoomLabel = nullptr;
	QProcess *m_indexerProcess = nullptr;
	QString m_currentFilePath;
};

} // namespace LogicGraph
