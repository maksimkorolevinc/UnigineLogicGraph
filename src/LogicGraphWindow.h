#pragma once

#include <QtNodes/DataFlowGraphModel>
#include <QtNodes/DataFlowGraphicsScene>

#include <QLabel>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

namespace LogicGraph
{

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
	void onSpawnDemoGraph();
	void onAddCSharpScript();
	void onImportCSharpAsGraph();
	void onExportGraphToCSharp();
	void onExecuteActions();
	void onSpawnNodeAtCenter(const QString &nodeType);
	void onScriptDoubleClicked(const QString &scriptFilePath);
	void onNodeTypeDropped(const QString &nodeType, const QPointF &scenePos);
	void onCSharpFilesDropped(const QStringList &filePaths, const QPointF &scenePos);
	void onGraphFileDropped(const QString &filePath);

private:
	bool saveToFile(const QString &filePath);
	bool loadFromFile(const QString &filePath);
	QString defaultGraphsDirectory() const;
	void updateStatusBar();
	void updateZoomLabel(double scale);

private:
	std::shared_ptr<QtNodes::NodeDelegateModelRegistry> m_registry;
	std::unique_ptr<QtNodes::DataFlowGraphModel> m_graphModel;
	QtNodes::DataFlowGraphicsScene *m_scene = nullptr;
	NodePaletteWidget *m_palette = nullptr;
	LogicGraphView *m_view = nullptr;
	QLabel *m_statusLabel = nullptr;
	QLabel *m_zoomLabel = nullptr;
	QString m_currentFilePath;
};

} // namespace LogicGraph
