#include "LogicGraphWindow.h"
#include "GraphStyles.h"
#include "LogicGraphView.h"
#include "NodePaletteWidget.h"
#include "NodeRegistry.h"
#include "csharp/CSharpToGraphConverter.h"
#include "nodes/CSharpScriptNode.h"
#include "nodes/ConstantNodes.h"
#include "nodes/MathNodes.h"
#include "nodes/UnigineNodes.h"

#include <UnigineFileSystem.h>
#include <UnigineLog.h>

#include <QtNodes/Definitions>
#include <QtNodes/UndoCommands>

#include <QAction>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSplitter>
#include <QTimer>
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

	m_palette = new NodePaletteWidget(m_registry, this);
	m_view = new LogicGraphView(m_scene, this);
	m_view->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	m_view->setScaleRange(0.2, 3.0);

	auto *splitter = new QSplitter(Qt::Horizontal, this);
	splitter->addWidget(m_palette);
	splitter->addWidget(m_view);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({220, 900});

	auto *toolbar = new QToolBar(this);
	toolbar->setMovable(false);

	QAction *paletteToggle = toolbar->addAction(QStringLiteral("Palette"));
	paletteToggle->setCheckable(true);
	paletteToggle->setChecked(true);
	connect(paletteToggle, &QAction::toggled, m_palette, &QWidget::setVisible);
	toolbar->addSeparator();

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
	toolbar->addAction(QStringLiteral("C# -> Graph..."), this, &LogicGraphWindow::onImportCSharpAsGraph);
	toolbar->addAction(QStringLiteral("Graph -> C#..."), this, &LogicGraphWindow::onExportGraphToCSharp);
	toolbar->addAction(QStringLiteral("Add C# Node..."), this, &LogicGraphWindow::onAddCSharpScript);
	toolbar->addSeparator();
	toolbar->addAction(QStringLiteral("Run UNIGINE Actions"), this, &LogicGraphWindow::onExecuteActions);

	m_statusLabel = new QLabel(this);
	m_statusLabel->setContentsMargins(6, 2, 6, 2);
	m_statusLabel->setStyleSheet(QStringLiteral("QLabel { color: #9ea6b4; font-size: 11px; }"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(toolbar);
	layout->addWidget(splitter, 1);
	layout->addWidget(m_statusLabel);

	connect(m_palette, &NodePaletteWidget::nodeDoubleClicked, this, &LogicGraphWindow::onSpawnNodeAtCenter);
	connect(m_view, &LogicGraphView::nodeTypeDropped, this, &LogicGraphWindow::onNodeTypeDropped);
	connect(m_view, &LogicGraphView::csharpFilesDropped, this, &LogicGraphWindow::onCSharpFilesDropped);
	connect(m_view, &LogicGraphView::graphFileDropped, this, &LogicGraphWindow::onGraphFileDropped);

	connect(m_graphModel.get(), &QtNodes::AbstractGraphModel::nodeCreated, this, [this](QtNodes::NodeId) {
		updateStatusBar();
	});
	connect(m_graphModel.get(), &QtNodes::AbstractGraphModel::nodeDeleted, this, [this](QtNodes::NodeId) {
		updateStatusBar();
	});

	updateStatusBar();
}

LogicGraphWindow::~LogicGraphWindow() = default;

QString LogicGraphWindow::defaultGraphsDirectory() const
{
	if (!m_currentFilePath.isEmpty())
		return QFileInfo(m_currentFilePath).absolutePath();

	const Unigine::String graphsAbs = Unigine::FileSystem::getAbsolutePath("logic_graphs");
	if (!graphsAbs.empty())
	{
		const QString qDir = QString::fromUtf8(graphsAbs.get());
		if (QDir(qDir).exists())
			return qDir;
	}

	const Unigine::String dataRoot = Unigine::FileSystem::getAbsolutePath("");
	if (!dataRoot.empty())
	{
		const QString qDir = QString::fromUtf8(dataRoot.get());
		if (QDir(qDir).exists())
			return qDir;
	}

	return QDir::currentPath();
}

void LogicGraphWindow::onNewGraph()
{
	m_scene->clearScene();
	m_currentFilePath.clear();
	updateStatusBar();
}

void LogicGraphWindow::onOpenGraph()
{
	const QString filePath = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Open Logic Graph"),
		defaultGraphsDirectory(),
		QStringLiteral("UNIGINE Logic Graph (*.ugraph *.json);;All Files (*.*)"));

	if (filePath.isEmpty())
		return;

	onGraphFileDropped(filePath);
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
		? defaultGraphsDirectory()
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

void LogicGraphWindow::onAddCSharpScript()
{
	const QStringList files = QFileDialog::getOpenFileNames(
		this,
		QStringLiteral("Add C# Script Node(s)"),
		defaultGraphsDirectory(),
		QStringLiteral("C# Scripts (*.cs);;All Files (*.*)"));

	if (files.isEmpty())
		return;

	QPointF pos = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);

	for (const QString &filePath : files)
	{
		const QtNodes::NodeId nodeId = m_graphModel->addNode(CSharpScriptNodeModel::Name());
		m_graphModel->setNodeData(nodeId, QtNodes::NodeRole::Position, pos);
		if (auto *csNode = m_graphModel->delegateModel<CSharpScriptNodeModel>(nodeId))
			csNode->setScriptPath(filePath);
		pos += QPointF(40.0, 220.0);
	}
	updateStatusBar();
}

void LogicGraphWindow::onImportCSharpAsGraph()
{
	const QString filePath = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Convert C# Script to Logic Graph"),
		defaultGraphsDirectory(),
		QStringLiteral("C# Scripts (*.cs);;All Files (*.*)"));

	if (filePath.isEmpty())
		return;

	m_scene->clearScene();
	m_currentFilePath.clear();

	const CSharpConversionResult res = importCSharpFileToGraph(filePath, *m_graphModel, QPointF(0.0, 0.0));
	if (!res.ok)
	{
		QMessageBox::warning(this, QStringLiteral("C# -> Logic Graph"), res.error);
		return;
	}

	onFitView();
	updateStatusBar();
	Unigine::Log::message("[LogicGraph] Converted '%s' (%s) -> %d nodes, %d connections (%d methods).\n",
		filePath.toUtf8().constData(),
		res.className.toUtf8().constData(),
		res.nodesCreated,
		res.connectionsCreated,
		res.methodsConverted);
}

void LogicGraphWindow::onExportGraphToCSharp()
{
	QString filePath = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Export Logic Graph to C# Component"),
		defaultGraphsDirectory(),
		QStringLiteral("C# Script (*.cs)"));

	if (filePath.isEmpty())
		return;

	if (!filePath.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive))
		filePath += QStringLiteral(".cs");

	QString className = QFileInfo(filePath).completeBaseName();
	className.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")));
	if (className.isEmpty() || className[0].isDigit())
		className.prepend(QStringLiteral("Logic_"));

	const QString code = exportGraphToCSharp(*m_graphModel, className);
	QFile outFile(filePath);
	if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
	{
		QMessageBox::warning(this, QStringLiteral("Graph -> C#"), QStringLiteral("Failed to write:\n%1").arg(filePath));
		return;
	}

	outFile.write(code.toUtf8());
	outFile.close();

	Unigine::Log::message("[LogicGraph] Exported C# component '%s' -> %s\n",
		className.toUtf8().constData(), filePath.toUtf8().constData());
	QMessageBox::information(this, QStringLiteral("Graph -> C#"),
		QStringLiteral("Exported C# component '%1' to:\n%2").arg(className, filePath));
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
		else if (auto *csNode = m_graphModel->delegateModel<CSharpScriptNodeModel>(nodeId))
		{
			csNode->logScriptState();
		}
	}
}

void LogicGraphWindow::onSpawnNodeAtCenter(const QString &nodeType)
{
	const QPointF center = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);
	onNodeTypeDropped(nodeType, center);
}

void LogicGraphWindow::onNodeTypeDropped(const QString &nodeType, const QPointF &scenePos)
{
	if (nodeType.isEmpty() || !m_scene)
		return;

	m_scene->undoStack().push(new QtNodes::CreateCommand(m_scene, nodeType, scenePos));
	updateStatusBar();
}

void LogicGraphWindow::onCSharpFilesDropped(const QStringList &filePaths, const QPointF &scenePos)
{
	if (filePaths.isEmpty() || !m_graphModel)
		return;

	const QPoint menuGlobalPos = QCursor::pos();

	// Defer popup menu until after QDrag::exec() / dropEvent() finishes cleanly
	// (critical for internal Qt drags such as UNIGINE Asset Browser).
	QTimer::singleShot(0, this, [this, filePaths, scenePos, menuGlobalPos]() {
		if (!m_graphModel)
			return;

		QMenu menu(this);
		QAction *convertReplace = menu.addAction(QStringLiteral("Convert C# to Logic Graph (Replace Canvas)"));
		menu.addAction(QStringLiteral("Convert C# to Logic Graph (Add Here)"));
		menu.addSeparator();
		QAction *addSingleNode = menu.addAction(QStringLiteral("Add as Single C# Script Node"));

		QFont bold = convertReplace->font();
		bold.setBold(true);
		convertReplace->setFont(bold);

		QAction *chosen = menu.exec(menuGlobalPos);
		if (!chosen)
			return;

		if (chosen == addSingleNode)
		{
			QPointF pos = scenePos;
			for (const QString &filePath : filePaths)
			{
				const QtNodes::NodeId nodeId = m_graphModel->addNode(CSharpScriptNodeModel::Name());
				m_graphModel->setNodeData(nodeId, QtNodes::NodeRole::Position, pos);
				if (auto *csNode = m_graphModel->delegateModel<CSharpScriptNodeModel>(nodeId))
					csNode->setScriptPath(filePath);
				Unigine::Log::message("[LogicGraph] Dropped C# script node: %s\n", filePath.toUtf8().constData());
				pos += QPointF(40.0, 220.0);
			}
			updateStatusBar();
			return;
		}

		if (chosen == convertReplace)
		{
			m_scene->clearScene();
			m_currentFilePath.clear();
		}

		QPointF origin = (chosen == convertReplace) ? QPointF(0.0, 0.0) : scenePos;
		for (const QString &filePath : filePaths)
		{
			const CSharpConversionResult res = importCSharpFileToGraph(filePath, *m_graphModel, origin);
			if (!res.ok)
			{
				QMessageBox::warning(this, QStringLiteral("C# -> Logic Graph"), res.error);
			}
			else
			{
				Unigine::Log::message("[LogicGraph] Converted '%s' (%s) -> %d nodes, %d connections (%d methods).\n",
					filePath.toUtf8().constData(),
					res.className.toUtf8().constData(),
					res.nodesCreated,
					res.connectionsCreated,
					res.methodsConverted);
			}
			origin += QPointF(0.0, 900.0);
		}

		onFitView();
		updateStatusBar();
	});
}

void LogicGraphWindow::onGraphFileDropped(const QString &filePath)
{
	if (!loadFromFile(filePath))
	{
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to load graph:\n%1").arg(filePath));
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
		QStringLiteral("%1  |  Nodes: %2  |  Drag nodes from Palette, RMB to add, or Drop .cs / .ugraph files onto canvas")
			.arg(fileText)
			.arg(count));
}

} // namespace LogicGraph
