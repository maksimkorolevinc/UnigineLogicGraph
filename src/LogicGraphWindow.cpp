#include "LogicGraphWindow.h"
#include "GraphStyles.h"
#include "NodeRegistry.h"
#include "nodes/ConstantNodes.h"
#include "nodes/MathNodes.h"
#include "nodes/UnigineNodes.h"

#include <QtNodes/Definitions>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPointF>
#include <QToolBar>
#include <QUndoStack>
#include <QVBoxLayout>

namespace LogicGraph
{

LogicGraphWindow::LogicGraphWindow(QWidget *parent)
	: QWidget(parent)
{
	applyUnigineDarkGraphStyle();

	m_registry = createDefaultNodeRegistry();
	m_graphModel = std::make_unique<QtNodes::DataFlowGraphModel>(m_registry);
	m_scene = new QtNodes::DataFlowGraphicsScene(*m_graphModel, this);
	m_scene->setGroupingEnabled(true);

	m_view = new QtNodes::GraphicsView(m_scene, this);
	m_view->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	m_view->setScaleRange(0.2, 3.0);

	auto *toolbar = new QToolBar(this);
	toolbar->setMovable(false);

	toolbar->addAction(QStringLiteral("New"), this, &LogicGraphWindow::onNewGraph);
	toolbar->addAction(QStringLiteral("Open..."), this, &LogicGraphWindow::onOpenGraph);
	toolbar->addAction(QStringLiteral("Save"), this, &LogicGraphWindow::onSaveGraph);
	toolbar->addAction(QStringLiteral("Save As..."), this, &LogicGraphWindow::onSaveGraphAs);
	toolbar->addSeparator();

	QAction *undoAction = m_scene->undoStack().createUndoAction(this, QStringLiteral("Undo"));
	QAction *redoAction = m_scene->undoStack().createRedoAction(this, QStringLiteral("Redo"));
	toolbar->addAction(undoAction);
	toolbar->addAction(redoAction);
	toolbar->addSeparator();

	toolbar->addAction(QStringLiteral("Fit View"), this, &LogicGraphWindow::onFitView);
	toolbar->addAction(QStringLiteral("Demo Graph"), this, &LogicGraphWindow::onSpawnDemoGraph);
	toolbar->addSeparator();
	toolbar->addAction(QStringLiteral("Run UNIGINE Actions"), this, &LogicGraphWindow::onExecuteActions);

	m_statusLabel = new QLabel(this);
	m_statusLabel->setContentsMargins(6, 2, 6, 2);
	m_statusLabel->setStyleSheet(QStringLiteral("QLabel { color: #9ea6b4; font-size: 11px; }"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(toolbar);
	layout->addWidget(m_view, 1);
	layout->addWidget(m_statusLabel);

	connect(m_graphModel.get(), &QtNodes::AbstractGraphModel::nodeCreated, this, [this](QtNodes::NodeId) {
		updateStatusBar();
	});
	connect(m_graphModel.get(), &QtNodes::AbstractGraphModel::nodeDeleted, this, [this](QtNodes::NodeId) {
		updateStatusBar();
	});

	updateStatusBar();
}

LogicGraphWindow::~LogicGraphWindow() = default;

void LogicGraphWindow::onNewGraph()
{
	m_scene->clearScene();
	m_currentFilePath.clear();
	updateStatusBar();
}

void LogicGraphWindow::onOpenGraph()
{
	const QString startDir = m_currentFilePath.isEmpty()
		? QDir::currentPath()
		: QFileInfo(m_currentFilePath).absolutePath();

	const QString filePath = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Open Logic Graph"),
		startDir,
		QStringLiteral("UNIGINE Logic Graph (*.ugraph *.json);;All Files (*.*)"));

	if (filePath.isEmpty())
		return;

	if (!loadFromFile(filePath))
	{
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to load graph:\n%1").arg(filePath));
	}
}

void LogicGraphWindow::onSaveGraph()
{
	if (m_currentFilePath.isEmpty())
	{
		onSaveGraphAs();
		return;
	}

	if (!saveToFile(m_currentFilePath))
	{
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to save graph:\n%1").arg(m_currentFilePath));
	}
}

void LogicGraphWindow::onSaveGraphAs()
{
	const QString startDir = m_currentFilePath.isEmpty()
		? QDir::currentPath()
		: m_currentFilePath;

	QString filePath = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Save Logic Graph"),
		startDir,
		QStringLiteral("UNIGINE Logic Graph (*.ugraph);;JSON (*.json)"));

	if (filePath.isEmpty())
		return;

	if (!filePath.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) &&
		!filePath.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
	{
		filePath += QStringLiteral(".ugraph");
	}

	if (!saveToFile(filePath))
	{
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to save graph:\n%1").arg(filePath));
	}
}

void LogicGraphWindow::onFitView()
{
	if (m_view)
		m_view->zoomFitAll();
}

void LogicGraphWindow::onSpawnDemoGraph()
{
	m_scene->clearScene();
	m_currentFilePath.clear();

	const QtNodes::NodeId idA = m_graphModel->addNode(FloatConstantModel::Name());
	const QtNodes::NodeId idB = m_graphModel->addNode(FloatConstantModel::Name());
	const QtNodes::NodeId idAdd = m_graphModel->addNode(AddNodeModel::Name());
	const QtNodes::NodeId idDisp = m_graphModel->addNode(DisplayFloatNodeModel::Name());

	m_graphModel->setNodeData(idA, QtNodes::NodeRole::Position, QPointF(-280.0, -90.0));
	m_graphModel->setNodeData(idB, QtNodes::NodeRole::Position, QPointF(-280.0, 50.0));
	m_graphModel->setNodeData(idAdd, QtNodes::NodeRole::Position, QPointF(-20.0, -20.0));
	m_graphModel->setNodeData(idDisp, QtNodes::NodeRole::Position, QPointF(240.0, -20.0));

	if (auto *nodeA = m_graphModel->delegateModel<FloatConstantModel>(idA))
	{
		QJsonObject state;
		state[QStringLiteral("value")] = 2.5;
		nodeA->load(state);
	}
	if (auto *nodeB = m_graphModel->delegateModel<FloatConstantModel>(idB))
	{
		QJsonObject state;
		state[QStringLiteral("value")] = 4.0;
		nodeB->load(state);
	}

	m_graphModel->addConnection(QtNodes::ConnectionId{idA, 0, idAdd, 0});
	m_graphModel->addConnection(QtNodes::ConnectionId{idB, 0, idAdd, 1});
	m_graphModel->addConnection(QtNodes::ConnectionId{idAdd, 0, idDisp, 0});

	onFitView();
	updateStatusBar();
}

void LogicGraphWindow::onExecuteActions()
{
	for (QtNodes::NodeId nodeId : m_graphModel->allNodeIds())
	{
		if (auto *logNode = m_graphModel->delegateModel<LogToConsoleNodeModel>(nodeId))
		{
			logNode->executeLog();
		}
		else if (auto *posNode = m_graphModel->delegateModel<SetNodePositionModel>(nodeId))
		{
			posNode->applyPosition();
		}
	}
}

bool LogicGraphWindow::saveToFile(const QString &filePath)
{
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		return false;

	const QJsonObject sceneJson = m_graphModel->save();
	file.write(QJsonDocument(sceneJson).toJson(QJsonDocument::Indented));
	file.close();

	m_currentFilePath = filePath;
	updateStatusBar();
	return true;
}

bool LogicGraphWindow::loadFromFile(const QString &filePath)
{
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly))
		return false;

	QJsonParseError err{};
	const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject())
		return false;

	m_scene->clearScene();
	m_graphModel->load(doc.object());
	m_currentFilePath = filePath;
	onFitView();
	updateStatusBar();
	return true;
}

void LogicGraphWindow::updateStatusBar()
{
	if (!m_statusLabel)
		return;

	const size_t count = m_graphModel ? m_graphModel->allNodeIds().size() : 0;
	const QString fileText = m_currentFilePath.isEmpty()
		? QStringLiteral("Unsaved graph")
		: QFileInfo(m_currentFilePath).fileName();

	m_statusLabel->setText(
		QStringLiteral("%1  |  Nodes: %2  |  RMB: Add node  |  Del: Delete  |  Ctrl+Z / Ctrl+Y: Undo / Redo")
			.arg(fileText)
			.arg(count));
}

} // namespace LogicGraph
