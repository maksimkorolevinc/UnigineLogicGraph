#pragma once

#include <QtNodes/DataFlowGraphModel>
#include <QtNodes/DataFlowGraphicsScene>
#include <QtNodes/GraphicsView>

#include <QLabel>
#include <QString>
#include <QWidget>

#include <memory>

namespace LogicGraph
{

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
	void onSpawnDemoGraph();
	void onExecuteActions();

private:
	bool saveToFile(const QString &filePath);
	bool loadFromFile(const QString &filePath);
	void updateStatusBar();

private:
	std::shared_ptr<QtNodes::NodeDelegateModelRegistry> m_registry;
	std::unique_ptr<QtNodes::DataFlowGraphModel> m_graphModel;
	QtNodes::DataFlowGraphicsScene *m_scene = nullptr;
	QtNodes::GraphicsView *m_view = nullptr;
	QLabel *m_statusLabel = nullptr;
	QString m_currentFilePath;
};

} // namespace LogicGraph
