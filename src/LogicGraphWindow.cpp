#include "LogicGraphWindow.h"
#include "GraphStyles.h"
#include "LogicGraphView.h"
#include "NodePaletteWidget.h"
#include "NodeRegistry.h"
#include "csharp/CSharpToGraphConverter.h"
#include "nodes/CSharpScriptNode.h"
#include "nodes/ConstantNodes.h"
#include "nodes/ExtendedNodes.h"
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
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <vector>

namespace LogicGraph
{

LogicGraphWindow::LogicGraphWindow(QWidget *parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("LogicGraphEditorWindow"));
	applyUnigineDarkGraphStyle();
	setStyleSheet(logicGraphWindowStylesheet());

	m_registry = createDefaultNodeRegistry();
	m_graphModel = std::make_unique<QtNodes::DataFlowGraphModel>(m_registry);
	m_scene = new QtNodes::DataFlowGraphicsScene(*m_graphModel, this);
	m_scene->setGroupingEnabled(true);

	m_palette = new NodePaletteWidget(m_registry, this);
	m_view = new LogicGraphView(m_scene, this);
	m_view->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	m_view->setScaleRange(0.2, 3.0);

	auto *splitter = new QSplitter(Qt::Horizontal, this);
	splitter->setHandleWidth(2);
	splitter->addWidget(m_palette);
	splitter->addWidget(m_view);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({240, 960});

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

	toolbar->addAction(QStringLiteral("Auto Layout"), this, &LogicGraphWindow::onAutoLayout);
	toolbar->addAction(QStringLiteral("Fit View"), this, &LogicGraphWindow::onFitView);
	toolbar->addAction(QStringLiteral("Demo Graph"), this, &LogicGraphWindow::onSpawnDemoGraph);
	toolbar->addSeparator();

	toolbar->addAction(QStringLiteral("C# -> Graph..."), this, &LogicGraphWindow::onImportCSharpAsGraph);
	toolbar->addAction(QStringLiteral("Graph -> C#..."), this, &LogicGraphWindow::onExportGraphToCSharp);
	toolbar->addAction(QStringLiteral("Add C# Node..."), this, &LogicGraphWindow::onAddCSharpScript);
	toolbar->addSeparator();

	toolbar->addAction(QStringLiteral("Run Actions"), this, &LogicGraphWindow::onExecuteActions);

	// Styled bottom status bar with Zoom controls
	auto *statusBar = new QFrame(this);
	statusBar->setObjectName(QStringLiteral("LogicGraphStatusBar"));
	auto *statusLayout = new QHBoxLayout(statusBar);
	statusLayout->setContentsMargins(8, 3, 8, 3);
	statusLayout->setSpacing(6);

	m_statusLabel = new QLabel(statusBar);
	m_statusLabel->setStyleSheet(QStringLiteral("QLabel { color: #9aa4b4; font-size: 11px; }"));

	auto *zoomOutBtn = new QPushButton(QStringLiteral("-"), statusBar);
	auto *zoomResetBtn = new QPushButton(QStringLiteral("100%"), statusBar);
	auto *zoomInBtn = new QPushButton(QStringLiteral("+"), statusBar);
	auto *zoomFitBtn = new QPushButton(QStringLiteral("Fit"), statusBar);

	zoomOutBtn->setFixedSize(24, 20);
	zoomResetBtn->setFixedHeight(20);
	zoomInBtn->setFixedSize(24, 20);
	zoomFitBtn->setFixedHeight(20);

	m_zoomLabel = new QLabel(QStringLiteral("100%"), statusBar);
	m_zoomLabel->setFixedWidth(44);
	m_zoomLabel->setAlignment(Qt::AlignCenter);
	m_zoomLabel->setStyleSheet(QStringLiteral("QLabel { color: #cdd5e2; font-size: 11px; font-weight: 600; }"));

	connect(zoomOutBtn, &QPushButton::clicked, m_view, &QtNodes::GraphicsView::scaleDown);
	connect(zoomInBtn, &QPushButton::clicked, m_view, &QtNodes::GraphicsView::scaleUp);
	connect(zoomResetBtn, &QPushButton::clicked, this, [this]() {
		if (m_view) m_view->setupScale(1.0);
	});
	connect(zoomFitBtn, &QPushButton::clicked, this, &LogicGraphWindow::onFitView);
	connect(m_view, &QtNodes::GraphicsView::scaleChanged, this, &LogicGraphWindow::updateZoomLabel);

	statusLayout->addWidget(m_statusLabel, 1);
	statusLayout->addWidget(zoomOutBtn);
	statusLayout->addWidget(m_zoomLabel);
	statusLayout->addWidget(zoomInBtn);
	statusLayout->addWidget(zoomResetBtn);
	statusLayout->addWidget(zoomFitBtn);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(toolbar);
	layout->addWidget(splitter, 1);
	layout->addWidget(statusBar);

	connect(m_palette, &NodePaletteWidget::nodeDoubleClicked, this, &LogicGraphWindow::onSpawnNodeAtCenter);
	connect(m_palette, &NodePaletteWidget::scriptDoubleClicked, this, &LogicGraphWindow::onScriptDoubleClicked);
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
	updateZoomLabel(m_view->getScale());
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

void LogicGraphWindow::onAutoLayout()
{
	if (!m_graphModel)
		return;

	const auto allIds = m_graphModel->allNodeIds();
	if (allIds.empty())
		return;

	std::unordered_map<QtNodes::NodeId, int> inDegree;
	std::unordered_map<QtNodes::NodeId, std::vector<QtNodes::NodeId>> adj;
	for (QtNodes::NodeId id : allIds)
		inDegree[id] = 0;

	for (QtNodes::NodeId id : allIds)
	{
		const auto conns = m_graphModel->allConnectionIds(id);
		for (const auto &cid : conns)
		{
			if (cid.outNodeId == id && inDegree.count(cid.inNodeId))
			{
				adj[id].push_back(cid.inNodeId);
				inDegree[cid.inNodeId]++;
			}
		}
	}

	std::unordered_map<QtNodes::NodeId, int> layer;
	std::queue<QtNodes::NodeId> q;
	for (const auto &[id, deg] : inDegree)
	{
		if (deg == 0)
		{
			layer[id] = 0;
			q.push(id);
		}
	}

	while (!q.empty())
	{
		const QtNodes::NodeId u = q.front();
		q.pop();
		for (QtNodes::NodeId v : adj[u])
		{
			layer[v] = std::max(layer[v], layer[u] + 1);
			if (--inDegree[v] == 0)
				q.push(v);
		}
	}

	for (QtNodes::NodeId id : allIds)
	{
		if (!layer.count(id))
			layer[id] = 0;
	}

	std::unordered_map<int, std::vector<QtNodes::NodeId>> columns;
	int maxLayer = 0;
	for (const auto &[id, col] : layer)
	{
		columns[col].push_back(id);
		maxLayer = std::max(maxLayer, col);
	}

	constexpr double kColSpacingX = 320.0;
	constexpr double kRowSpacingY = 175.0;

	for (int col = 0; col <= maxLayer; ++col)
	{
		auto &nodesInCol = columns[col];
		std::sort(nodesInCol.begin(), nodesInCol.end());
		const double totalH = static_cast<double>(nodesInCol.size()) * kRowSpacingY;
		for (size_t row = 0; row < nodesInCol.size(); ++row)
		{
			const double x = static_cast<double>(col) * kColSpacingX;
			const double y = static_cast<double>(row) * kRowSpacingY - totalH * 0.5;
			m_graphModel->setNodeData(nodesInCol[row], QtNodes::NodeRole::Position, QPointF(x, y));
		}
	}

	onFitView();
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

	if (m_palette)
		m_palette->refreshProjectScripts();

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
			logNode->executeLog();
		else if (auto *posNode = m_graphModel->delegateModel<SetNodePositionModel>(nodeId))
			posNode->applyPosition();
		else if (auto *scaleNode = m_graphModel->delegateModel<SetNodeScaleModel>(nodeId))
			scaleNode->applyScale();
		else if (auto *enNode = m_graphModel->delegateModel<SetNodeEnabledModel>(nodeId))
			enNode->applyEnabled();
		else if (auto *rotNode = m_graphModel->delegateModel<RotateNodeModel>(nodeId))
			rotNode->applyRotation();
		else if (auto *findNode = m_graphModel->delegateModel<FindNodeByNameModel>(nodeId))
			findNode->lookup();
		else if (auto *csNode = m_graphModel->delegateModel<CSharpScriptNodeModel>(nodeId))
			csNode->logScriptState();
	}
}

void LogicGraphWindow::onSpawnNodeAtCenter(const QString &nodeType)
{
	const QPointF center = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);
	onNodeTypeDropped(nodeType, center);
}

void LogicGraphWindow::onScriptDoubleClicked(const QString &scriptFilePath)
{
	const QPointF center = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);
	onCSharpFilesDropped({scriptFilePath}, center);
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

	// Defer popup menu until after QDrag::exec() / dropEvent() finishes cleanly.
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
		QStringLiteral("%1   |   Nodes: %2   |   RMB: Add node   |   Del: Delete   |   Drag from Palette / Project C# / Asset Browser")
			.arg(fileText)
			.arg(count));
}

void LogicGraphWindow::updateZoomLabel(double scale)
{
	if (!m_zoomLabel)
		return;
	const int pct = static_cast<int>(std::round(scale * 100.0));
	m_zoomLabel->setText(QStringLiteral("%1%").arg(pct));
}

} // namespace LogicGraph
