#include "LogicGraphWindow.h"
#include "GraphStyles.h"
#include "LogicGraphView.h"
#include "NodePaletteWidget.h"
#include "codegen/CSharpComponentBackend.h"
#include "editor/BlueprintDebugServer.h"
#include "editor/BlueprintGraphModel.h"
#include "editor/BlueprintGraphicsScene.h"
#include "editor/BlueprintSearchPanel.h"
#include "editor/CommentBoxGraphicsItem.h"
#include "editor/CompileOutputPanel.h"
#include "editor/DetailsPanel.h"
#include "editor/MyBlueprintPanel.h"
#include "editor/UnigineBridge.h"

#include <UnigineEngine.h>
#include <UnigineFileSystem.h>
#include <UnigineLog.h>
#include <UnigineProperties.h>
#include <editor/UnigineAssetManager.h>
#include <editor/UnigineSelection.h>

#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/ConnectionState.hpp>
#include <QtNodes/internal/NodeGraphicsObject.hpp>

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSizePolicy>
#include <QSplitter>
#include <QTabBar>
#include <QTextEdit>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QUrl>
#include <QVBoxLayout>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <vector>

namespace LogicGraph
{

namespace
{

QString sanitizeClassNameFromFile(const QString &filePath)
{
	QString stem = QFileInfo(filePath).completeBaseName().trimmed();
	stem.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]+")), QStringLiteral("_"));
	QStringList parts = stem.split(QLatin1Char('_'), Qt::SkipEmptyParts);
	QString camel;
	for (QString part : parts)
	{
		if (part.isEmpty())
			continue;
		part[0] = part[0].toUpper();
		camel += part;
	}
	if (camel.isEmpty())
		return QStringLiteral("NewBlueprintComponent");
	if (camel[0].isDigit())
		camel.prepend(QLatin1Char('_'));
	return camel;
}

QString currentModuleDirectory()
{
#ifdef _WIN32
	HMODULE hModule = nullptr;
	if (GetModuleHandleExW(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&currentModuleDirectory),
			&hModule))
	{
		wchar_t buf[MAX_PATH * 4]{};
		const DWORD len = GetModuleFileNameW(hModule, buf, static_cast<DWORD>(std::size(buf)));
		if (len > 0)
			return QFileInfo(QString::fromWCharArray(buf, static_cast<int>(len))).absolutePath();
	}
#endif
	return {};
}

Core::BlueprintDocument buildDemoBlueprintDocument()
{
	Core::BlueprintDocument doc;
	doc.className = QStringLiteral("SampleBlueprintMover");
	doc.variables = {
		{QStringLiteral("var_speed"), QStringLiteral("speed"), QStringLiteral("core.float"), 3.5, true, QStringLiteral("Movement"), QStringLiteral("Units per second")},
		{QStringLiteral("var_active"), QStringLiteral("isActive"), QStringLiteral("core.bool"), true, true, QStringLiteral("Movement"), QString()},
		{QStringLiteral("var_axis"), QStringLiteral("moveAxis"), QStringLiteral("unigine.vec3"), QJsonArray{0.0, 1.0, 0.0}, true, QStringLiteral("Movement"), QString()},
		{QStringLiteral("var_pulses"), QStringLiteral("pulseCount"), QStringLiteral("core.int"), 3, true, QStringLiteral("Effects"), QString()}
	};

	Core::FunctionGraph &g = doc.eventGraph();

	const quint64 nInit = g.addNode(QStringLiteral("core.event.init"), QPointF(-420.0, -260.0));
	const quint64 nFor = g.addNode(QStringLiteral("core.flow.for_loop"), QPointF(-120.0, -260.0));
	const quint64 nGetPulses = g.addNode(QStringLiteral("core.var.get"), QPointF(-420.0, -140.0), {{QStringLiteral("variableId"), QStringLiteral("var_pulses")}});
	const quint64 nSubOne = g.addNode(QStringLiteral("core.math.sub_int"), QPointF(-260.0, -140.0));
	if (auto *sub = g.findNode(nSubOne))
		sub->pinDefaultValues.insert(QStringLiteral("b"), 1);
	const quint64 nConcat = g.addNode(QStringLiteral("core.string.concat"), QPointF(160.0, -140.0));
	if (auto *cat = g.findNode(nConcat))
	{
		cat->pinDefaultValues.insert(QStringLiteral("a"), QStringLiteral("Pulse #"));
		cat->pinDefaultValues.insert(QStringLiteral("separator"), QStringLiteral(""));
	}
	const quint64 nLogPulse = g.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(420.0, -260.0));

	g.addWire(nInit, QStringLiteral("exec"), nFor, QStringLiteral("exec"));
	g.addWire(nGetPulses, QStringLiteral("value"), nSubOne, QStringLiteral("a"));
	g.addWire(nSubOne, QStringLiteral("result"), nFor, QStringLiteral("last"));
	g.addWire(nFor, QStringLiteral("body"), nLogPulse, QStringLiteral("exec"));
	g.addWire(nFor, QStringLiteral("index"), nConcat, QStringLiteral("b"));
	g.addWire(nConcat, QStringLiteral("result"), nLogPulse, QStringLiteral("message"));

	const quint64 nUpdate = g.addNode(QStringLiteral("core.event.update"), QPointF(-420.0, 60.0));
	const quint64 nBranch = g.addNode(QStringLiteral("core.flow.branch"), QPointF(-140.0, 60.0));
	const quint64 nGetActive = g.addNode(QStringLiteral("core.var.get"), QPointF(-420.0, 170.0), {{QStringLiteral("variableId"), QStringLiteral("var_active")}});
	const quint64 nGetSpeed = g.addNode(QStringLiteral("core.var.get"), QPointF(-420.0, 260.0), {{QStringLiteral("variableId"), QStringLiteral("var_speed")}});
	const quint64 nGetAxis = g.addNode(QStringLiteral("core.var.get"), QPointF(-420.0, 350.0), {{QStringLiteral("variableId"), QStringLiteral("var_axis")}});
	const quint64 nCallDelta = g.addNode(QStringLiteral("core.func.call"), QPointF(-80.0, 290.0), {{QStringLiteral("graphId"), QStringLiteral("func_compute_delta")}});
	const quint64 nTranslate = g.addNode(QStringLiteral("unigine.node.world_translate"), QPointF(340.0, 60.0));

	g.addWire(nUpdate, QStringLiteral("exec"), nBranch, QStringLiteral("exec"));
	g.addWire(nGetActive, QStringLiteral("value"), nBranch, QStringLiteral("condition"));
	g.addWire(nBranch, QStringLiteral("true"), nTranslate, QStringLiteral("exec"));
	g.addWire(nGetSpeed, QStringLiteral("value"), nCallDelta, QStringLiteral("p_speed"));
	g.addWire(nGetAxis, QStringLiteral("value"), nCallDelta, QStringLiteral("p_axis"));
	g.addWire(nCallDelta, QStringLiteral("p_delta"), nTranslate, QStringLiteral("delta"));
	g.comments.push_back(Core::CommentBox{
		g.allocateId(),
		QStringLiteral("Frame Movement"),
		QPointF(-470.0, -10.0),
		QSizeF(1080.0, 480.0),
		QStringLiteral("#47809D")
	});

	// Pure helper function tab showcasing Phase 2 Blueprint Functions
	Core::FunctionGraph fn;
	fn.id = QStringLiteral("func_compute_delta");
	fn.name = QStringLiteral("ComputeFrameDelta");
	fn.isEventGraph = false;
	fn.isPure = true;
	fn.accessModifier = QStringLiteral("private");
	fn.inputs = {
		{QStringLiteral("p_speed"), QStringLiteral("moveSpeed"), QStringLiteral("core.float"), 1.0},
		{QStringLiteral("p_axis"), QStringLiteral("axis"), QStringLiteral("unigine.vec3"), QJsonArray{0.0, 1.0, 0.0}}
	};
	fn.outputs = {
		{QStringLiteral("p_delta"), QStringLiteral("delta"), QStringLiteral("unigine.vec3"), QJsonValue()}
	};
	const quint64 fnEntry = fn.addNode(QStringLiteral("core.func.entry"), QPointF(-320.0, 0.0));
	const quint64 fnIfps = fn.addNode(QStringLiteral("unigine.game.ifps"), QPointF(-320.0, 120.0));
	const quint64 fnMul = fn.addNode(QStringLiteral("core.math.mul_float"), QPointF(-60.0, 40.0));
	const quint64 fnScale = fn.addNode(QStringLiteral("core.vec3.scale"), QPointF(180.0, 20.0));
	const quint64 fnRet = fn.addNode(QStringLiteral("core.func.return"), QPointF(420.0, 20.0));

	fn.addWire(fnEntry, QStringLiteral("p_speed"), fnMul, QStringLiteral("a"));
	fn.addWire(fnIfps, QStringLiteral("ifps"), fnMul, QStringLiteral("b"));
	fn.addWire(fnEntry, QStringLiteral("p_axis"), fnScale, QStringLiteral("vec"));
	fn.addWire(fnMul, QStringLiteral("result"), fnScale, QStringLiteral("scale"));
	fn.addWire(fnScale, QStringLiteral("result"), fnRet, QStringLiteral("p_delta"));

	doc.graphs.push_back(std::move(fn));

	return doc;
}

} // namespace

LogicGraphWindow::LogicGraphWindow(QWidget *parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("LogicGraphEditorWindow"));
	setFocusPolicy(Qt::ClickFocus);
	applyUnigineDarkGraphStyle();
	setStyleSheet(logicGraphWindowStylesheet());

	m_graphModel = std::make_unique<Editor::BlueprintGraphModel>(nullptr);
	m_graphModel->reloadExternalCatalogs(discoverCatalogDirectories());

	m_debugServer = std::make_unique<Editor::BlueprintDebugServer>(this);
	m_debugServer->start(Editor::BlueprintDebugServer::kDefaultDebugPort);
	m_debugRepaintTimer = new QTimer(this);
	m_debugRepaintTimer->setInterval(33);
	connect(m_debugRepaintTimer, &QTimer::timeout, this, [this]() {
		const bool keepRunning = m_graphModel ? m_graphModel->pruneExpiredTraceGlow() : false;
		if (m_scene)
			m_scene->update();
		if (!keepRunning && m_debugRepaintTimer)
			m_debugRepaintTimer->stop();
	});

	m_scene = new Editor::BlueprintGraphicsScene(*m_graphModel, this);
	m_myBlueprint = new Editor::MyBlueprintPanel(m_graphModel.get(), this);
	m_palette = new NodePaletteWidget(m_graphModel.get(), this);
	m_detailsPanel = new Editor::DetailsPanel(m_graphModel.get(), this);
	m_searchPanel = new Editor::BlueprintSearchPanel(m_graphModel.get(), this);
	m_compileOutput = new Editor::CompileOutputPanel(this);

	m_view = new LogicGraphView(m_scene, this);
	m_view->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	m_view->setScaleRange(0.2, 3.0);

	// Left sidebar: unified 3-tab panel (My Graph | Nodes | Project)
	m_palette->prependPrimaryTab(m_myBlueprint, QStringLiteral("My Graph"));
	m_leftSidebar = m_palette;
	m_leftSidebar->setMinimumWidth(210);

	// Center column: Graph Tabs + Graph View + collapsible Find / Output drawers
	m_graphTabs = new QTabBar(this);
	m_graphTabs->setObjectName(QStringLiteral("LogicGraphTabs"));
	m_graphTabs->setExpanding(false);
	m_graphTabs->setDrawBase(false);

	m_searchPanel->setVisible(false);
	m_compileOutput->setVisible(false);
	m_centerSplitter = new QSplitter(Qt::Vertical, this);
	m_centerSplitter->setHandleWidth(1);
	m_centerSplitter->addWidget(m_view);
	m_centerSplitter->addWidget(m_searchPanel);
	m_centerSplitter->addWidget(m_compileOutput);
	m_centerSplitter->setStretchFactor(0, 1);
	m_centerSplitter->setStretchFactor(1, 0);
	m_centerSplitter->setStretchFactor(2, 0);
	m_centerSplitter->setSizes({620, 155, 115});

	auto *centerContainer = new QWidget(this);
	auto *centerLayout = new QVBoxLayout(centerContainer);
	centerLayout->setContentsMargins(0, 0, 0, 0);
	centerLayout->setSpacing(0);
	centerLayout->addWidget(m_graphTabs);
	centerLayout->addWidget(m_centerSplitter, 1);

	// Main horizontal layout: Left Sidebar | Graph Canvas | Details Inspector
	m_detailsPanel->setMinimumWidth(220);
	auto *mainSplitter = new QSplitter(Qt::Horizontal, this);
	mainSplitter->setHandleWidth(1);
	mainSplitter->addWidget(m_leftSidebar);
	mainSplitter->addWidget(centerContainer);
	mainSplitter->addWidget(m_detailsPanel);
	mainSplitter->setCollapsible(0, false);
	mainSplitter->setCollapsible(2, false);
	mainSplitter->setStretchFactor(0, 0);
	mainSplitter->setStretchFactor(1, 1);
	mainSplitter->setStretchFactor(2, 0);
	mainSplitter->setSizes({245, 995, 260});

	auto *toolbar = new QToolBar(this);
	toolbar->setObjectName(QStringLiteral("LogicGraphToolBar"));
	toolbar->setMovable(false);

	// Left group: File ▾, Edit ▾, Save, Undo, Redo, Compile, Attach [, Open Asset]
	auto *fileBtn = new QToolButton(toolbar);
	fileBtn->setText(QStringLiteral("File"));
	fileBtn->setPopupMode(QToolButton::InstantPopup);
	fileBtn->setAutoRaise(true);
	fileBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
	fileBtn->setProperty("lgMenuBtn", true);
	auto *fileMenu = new QMenu(fileBtn);
	fileMenu->addAction(QStringLiteral("New Empty Graph"), this, &LogicGraphWindow::onNewGraph);
	fileMenu->addAction(QStringLiteral("New Blueprint Asset..."), this, &LogicGraphWindow::onCreateNewGraphAsset);
	fileMenu->addAction(QStringLiteral("Open..."), this, &LogicGraphWindow::onOpenGraph);
	fileMenu->addSeparator();
	fileMenu->addAction(QStringLiteral("Save (Ctrl+S)"), this, &LogicGraphWindow::onSaveGraph);
	fileMenu->addAction(QStringLiteral("Save As... (Ctrl+Shift+S)"), this, &LogicGraphWindow::onSaveGraphAs);
	fileMenu->addSeparator();
	fileMenu->addAction(QStringLiteral("Load Demo Blueprint"), this, &LogicGraphWindow::onSpawnDemoBlueprint);
	fileBtn->setMenu(fileMenu);
	toolbar->addWidget(fileBtn);

	auto *editBtn = new QToolButton(toolbar);
	editBtn->setText(QStringLiteral("Edit"));
	editBtn->setPopupMode(QToolButton::InstantPopup);
	editBtn->setAutoRaise(true);
	editBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
	editBtn->setProperty("lgMenuBtn", true);
	auto *editMenu = new QMenu(editBtn);
	QAction *editUndoAct = editMenu->addAction(QStringLiteral("Undo (Ctrl+Z)"), &m_graphModel->undoStack(), &QUndoStack::undo);
	QAction *editRedoAct = editMenu->addAction(QStringLiteral("Redo (Ctrl+Y)"), &m_graphModel->undoStack(), &QUndoStack::redo);
	editMenu->addSeparator();
	QAction *editCutAct = editMenu->addAction(QStringLiteral("Cut (Ctrl+X)"), this, &LogicGraphWindow::onCutSelected);
	QAction *editCopyAct = editMenu->addAction(QStringLiteral("Copy (Ctrl+C)"), this, &LogicGraphWindow::onCopySelected);
	QAction *editPasteAct = editMenu->addAction(QStringLiteral("Paste (Ctrl+V)"), this, &LogicGraphWindow::onPasteClipboard);
	QAction *editDupAct = editMenu->addAction(QStringLiteral("Duplicate (Ctrl+D)"), this, &LogicGraphWindow::onDuplicateSelectedNodes);
	QAction *editDelAct = editMenu->addAction(QStringLiteral("Delete (Del)"), this, &LogicGraphWindow::onDeleteSelected);
	editMenu->addSeparator();
	editMenu->addAction(QStringLiteral("Add Comment Box (C)"), this, &LogicGraphWindow::onAddCommentBox);
	editMenu->addAction(QStringLiteral("Find in Blueprint... (Ctrl+F)"), this, &LogicGraphWindow::onOpenFindInBlueprint);
	editMenu->addSeparator();
	QAction *editBreakpointAct = editMenu->addAction(QStringLiteral("Toggle Breakpoint (F9)"), this, &LogicGraphWindow::onToggleBreakpointSelected);
	QAction *editClearBpsAct = editMenu->addAction(QStringLiteral("Clear All Breakpoints"), this, &LogicGraphWindow::onClearAllBreakpoints);
	editMenu->addSeparator();
	QAction *editCollapseAct = editMenu->addAction(QStringLiteral("Collapse to Function..."), this, &LogicGraphWindow::onCollapseSelectionToFunction);
	QMenu *editAlignMenu = editMenu->addMenu(QStringLiteral("Align"));
	QAction *editAlignLeftAct = editAlignMenu->addAction(QStringLiteral("Align Left"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Left); });
	QAction *editAlignRightAct = editAlignMenu->addAction(QStringLiteral("Align Right"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Right); });
	QAction *editAlignTopAct = editAlignMenu->addAction(QStringLiteral("Align Top"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Top); });
	QAction *editAlignBottomAct = editAlignMenu->addAction(QStringLiteral("Align Bottom"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Bottom); });
	editAlignMenu->addSeparator();
	QAction *editDistHorizAct = editAlignMenu->addAction(QStringLiteral("Distribute Horizontally"), this, [this]() { onDistributeSelectedNodes(true); });
	QAction *editDistVertAct = editAlignMenu->addAction(QStringLiteral("Distribute Vertically"), this, [this]() { onDistributeSelectedNodes(false); });

	connect(editMenu, &QMenu::aboutToShow, this, [this, editUndoAct, editRedoAct, editCutAct, editCopyAct, editPasteAct, editDupAct, editDelAct, editBreakpointAct, editClearBpsAct, editCollapseAct, editAlignLeftAct, editAlignRightAct, editAlignTopAct, editAlignBottomAct, editDistHorizAct, editDistVertAct]() {
		const bool canUndo = m_graphModel && m_graphModel->undoStack().canUndo();
		const bool canRedo = m_graphModel && m_graphModel->undoStack().canRedo();
		const QString undoTxt = m_graphModel ? m_graphModel->undoStack().undoText() : QString();
		const QString redoTxt = m_graphModel ? m_graphModel->undoStack().redoText() : QString();
		editUndoAct->setEnabled(canUndo);
		editUndoAct->setText(undoTxt.isEmpty() ? QStringLiteral("Undo (Ctrl+Z)") : QStringLiteral("Undo %1 (Ctrl+Z)").arg(undoTxt));
		editRedoAct->setEnabled(canRedo);
		editRedoAct->setText(redoTxt.isEmpty() ? QStringLiteral("Redo (Ctrl+Y)") : QStringLiteral("Redo %1 (Ctrl+Y)").arg(redoTxt));

		bool hasCopyable = false;
		bool hasCompleteWire = false;
		size_t selectedNodeCount = 0;
		if (m_scene && m_graphModel)
		{
			selectedNodeCount = m_scene->selectedNodes().size();
			hasCopyable = !m_scene->selectedCommentIds().empty();
			if (!hasCopyable)
			{
				for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
				{
					if (!ngo)
						continue;
					const Core::NodeInstance *ni = m_graphModel->activeGraph().findNode(static_cast<quint64>(ngo->nodeId()));
					if (ni && ni->descriptorId != QStringLiteral("core.func.entry"))
					{
						hasCopyable = true;
						break;
					}
				}
			}
			for (QGraphicsItem *item : m_scene->selectedItems())
			{
				if (auto *cgo = qgraphicsitem_cast<QtNodes::ConnectionGraphicsObject *>(item))
				{
					if (cgo->connectionState().requiredPort() == QtNodes::PortType::None)
					{
						hasCompleteWire = true;
						break;
					}
				}
			}
		}

		editCutAct->setEnabled(hasCopyable);
		editCopyAct->setEnabled(hasCopyable);
		editDupAct->setEnabled(hasCopyable);
		editPasteAct->setEnabled(hasValidClipboardPayload());
		editDelAct->setEnabled(hasCopyable || hasCompleteWire);
		editBreakpointAct->setEnabled(canToggleBreakpointOnSelection());
		editClearBpsAct->setEnabled(m_graphModel && !m_graphModel->allBreakpointKeys().isEmpty());
		editCollapseAct->setEnabled(canCollapseCurrentSelection());
		const bool canAlign = (selectedNodeCount >= 2);
		const bool canDistribute = (selectedNodeCount >= 3);
		editAlignLeftAct->setEnabled(canAlign);
		editAlignRightAct->setEnabled(canAlign);
		editAlignTopAct->setEnabled(canAlign);
		editAlignBottomAct->setEnabled(canAlign);
		editDistHorizAct->setEnabled(canDistribute);
		editDistVertAct->setEnabled(canDistribute);
	});
	editBtn->setMenu(editMenu);
	toolbar->addWidget(editBtn);

	toolbar->addAction(QStringLiteral("Save"), this, &LogicGraphWindow::onSaveGraph);
	toolbar->addSeparator();

	QAction *undoAct = toolbar->addAction(QStringLiteral("Undo"), &m_graphModel->undoStack(), &QUndoStack::undo);
	undoAct->setEnabled(false);
	undoAct->setToolTip(QStringLiteral("Undo (Ctrl+Z)"));
	connect(&m_graphModel->undoStack(), &QUndoStack::canUndoChanged, undoAct, &QAction::setEnabled);
	connect(&m_graphModel->undoStack(), &QUndoStack::undoTextChanged, undoAct, [undoAct](const QString &txt) {
		undoAct->setToolTip(txt.isEmpty()
			? QStringLiteral("Undo (Ctrl+Z)")
			: QStringLiteral("Undo %1 (Ctrl+Z)").arg(txt));
	});

	QAction *redoAct = toolbar->addAction(QStringLiteral("Redo"), &m_graphModel->undoStack(), &QUndoStack::redo);
	redoAct->setEnabled(false);
	redoAct->setToolTip(QStringLiteral("Redo (Ctrl+Y)"));
	connect(&m_graphModel->undoStack(), &QUndoStack::canRedoChanged, redoAct, &QAction::setEnabled);
	connect(&m_graphModel->undoStack(), &QUndoStack::redoTextChanged, redoAct, [redoAct](const QString &txt) {
		redoAct->setToolTip(txt.isEmpty()
			? QStringLiteral("Redo (Ctrl+Y)")
			: QStringLiteral("Redo %1 (Ctrl+Y)").arg(txt));
	});
	toolbar->addSeparator();

	QAction *compileAct = toolbar->addAction(QStringLiteral("Compile"), this, &LogicGraphWindow::onCompileBlueprint);
	compileAct->setToolTip(QStringLiteral("Compile Blueprint to C# (F7 / Ctrl+B)"));
	if (QWidget *compileBtn = toolbar->widgetForAction(compileAct))
		compileBtn->setObjectName(QStringLiteral("LogicGraphCompileButton"));

	m_debugModeAction = toolbar->addAction(QStringLiteral("Debug"));
	m_debugModeAction->setCheckable(true);
	m_debugModeAction->setChecked(false);
	m_debugModeAction->setToolTip(QStringLiteral("Compile Blueprint with Live Debugging & Execution Tracing (Play Mode)"));
	if (QWidget *dbgBtn = toolbar->widgetForAction(m_debugModeAction))
		dbgBtn->setObjectName(QStringLiteral("LogicGraphDebugButton"));
	connect(m_debugModeAction, &QAction::toggled, this, [this](bool checked) {
		if (checked && m_compileOutput)
		{
			m_compileOutput->appendStatusMessage(
				QStringLiteral("[Debug] Live Debug enabled — compile Blueprint (F7) before launching Play Mode."));
		}
		if (!checked && m_graphModel)
		{
			m_graphModel->clearDebugTraceState();
			if (m_scene)
				m_scene->update();
		}
		refreshDebugUiState();
	});

	m_debugInstanceCombo = new QComboBox(toolbar);
	m_debugInstanceCombo->setFixedWidth(135);
	m_debugInstanceCombo->setToolTip(QStringLiteral("Filter live trace / pause by running Node instance"));
	m_debugInstanceCombo->addItem(QStringLiteral("All Instances"), static_cast<qint64>(0));
	m_debugInstanceComboAction = toolbar->addWidget(m_debugInstanceCombo);
	m_debugInstanceComboAction->setVisible(false);
	connect(m_debugInstanceCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
		m_debugFilterInstanceId = (index >= 0) ? m_debugInstanceCombo->itemData(index).toLongLong() : 0;
		refreshDebugUiState();
	});

	m_debugContinueAction = toolbar->addAction(QStringLiteral("Continue"), this, &LogicGraphWindow::onDebugContinue);
	m_debugContinueAction->setToolTip(QStringLiteral("Resume paused Blueprint execution (F5)"));
	if (QWidget *contBtn = toolbar->widgetForAction(m_debugContinueAction))
		contBtn->setObjectName(QStringLiteral("LogicGraphContinueButton"));
	m_debugContinueAction->setVisible(false);

	m_debugStepAction = toolbar->addAction(QStringLiteral("Step"), this, &LogicGraphWindow::onDebugStep);
	m_debugStepAction->setToolTip(QStringLiteral("Step to next execution node (F10)"));
	if (QWidget *stepBtn = toolbar->widgetForAction(m_debugStepAction))
		stepBtn->setObjectName(QStringLiteral("LogicGraphStepButton"));
	m_debugStepAction->setVisible(false);

	m_attachAction = toolbar->addAction(QStringLiteral("Attach to Selected"), this, &LogicGraphWindow::onAttachToSelectedNodes);
	m_attachAction->setToolTip(QStringLiteral("Attach this compiled component to currently selected node(s) in the UNIGINE scene"));
	m_openSelectedAssetAction = toolbar->addAction(QStringLiteral("Open Asset"), this, &LogicGraphWindow::onOpenSelectedEditorAsset);
	m_openSelectedAssetAction->setVisible(false);

	auto *spacer = new QWidget(toolbar);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	toolbar->addWidget(spacer);

	// Right group: View ▾, Tools ▾
	auto *viewBtn = new QToolButton(toolbar);
	viewBtn->setText(QStringLiteral("View"));
	viewBtn->setPopupMode(QToolButton::InstantPopup);
	viewBtn->setAutoRaise(true);
	viewBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
	viewBtn->setProperty("lgMenuBtn", true);
	auto *viewMenu = new QMenu(viewBtn);
	QAction *leftToggle = viewMenu->addAction(QStringLiteral("Left Panel"));
	leftToggle->setCheckable(true);
	leftToggle->setChecked(true);
	connect(leftToggle, &QAction::toggled, m_leftSidebar, &QWidget::setVisible);

	QAction *detailsToggle = viewMenu->addAction(QStringLiteral("Inspector"));
	detailsToggle->setCheckable(true);
	detailsToggle->setChecked(true);
	connect(detailsToggle, &QAction::toggled, m_detailsPanel, &QWidget::setVisible);

	m_searchViewAction = viewMenu->addAction(QStringLiteral("Find in Blueprint (Ctrl+F)"));
	m_searchViewAction->setCheckable(true);
	m_searchViewAction->setChecked(false);
	connect(m_searchViewAction, &QAction::toggled, this, &LogicGraphWindow::setSearchPanelVisible);

	m_outputLogViewAction = viewMenu->addAction(QStringLiteral("Output Log"));
	m_outputLogViewAction->setCheckable(true);
	m_outputLogViewAction->setChecked(false);
	connect(m_outputLogViewAction, &QAction::toggled, this, &LogicGraphWindow::setOutputLogVisible);

	viewMenu->addSeparator();
	viewMenu->addAction(QStringLiteral("Frame / Fit (F)"), this, &LogicGraphWindow::onFrameSelectionOrFit);
	viewMenu->addAction(QStringLiteral("Auto Layout"), this, &LogicGraphWindow::onAutoLayout);
	viewBtn->setMenu(viewMenu);
	toolbar->addWidget(viewBtn);

	auto *toolsBtn = new QToolButton(toolbar);
	toolsBtn->setText(QStringLiteral("Tools"));
	toolsBtn->setPopupMode(QToolButton::InstantPopup);
	toolsBtn->setAutoRaise(true);
	toolsBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
	toolsBtn->setProperty("lgMenuBtn", true);
	auto *toolsMenu = new QMenu(toolsBtn);
	toolsMenu->addAction(QStringLiteral("Add Comment Box (C)"), this, &LogicGraphWindow::onAddCommentBox);
	toolsMenu->addSeparator();
	toolsMenu->addAction(QStringLiteral("Index Project C#"), this, &LogicGraphWindow::onIndexProjectCSharp);
	toolsMenu->addAction(QStringLiteral("Reload Node Catalogs"), this, &LogicGraphWindow::onReloadCatalogs);
	toolsBtn->setMenu(toolsMenu);
	toolbar->addWidget(toolsBtn);

	// Bottom status bar
	auto *statusBar = new QFrame(this);
	statusBar->setObjectName(QStringLiteral("LogicGraphStatusBar"));
	auto *statusLayout = new QHBoxLayout(statusBar);
	statusLayout->setContentsMargins(8, 2, 8, 2);
	statusLayout->setSpacing(4);

	m_statusLabel = new QLabel(statusBar);
	m_statusLabel->setProperty("lgRole", QStringLiteral("status"));

	m_debugStatusBtn = new QToolButton(statusBar);
	m_debugStatusBtn->setText(QStringLiteral("Live"));
	m_debugStatusBtn->setAutoRaise(true);
	m_debugStatusBtn->setProperty("lgCompact", true);
	m_debugStatusBtn->setFixedHeight(20);
	m_debugStatusBtn->setVisible(false);
	m_debugStatusBtn->setToolTip(QStringLiteral("Live Debugger status (click to jump to paused node)"));
	connect(m_debugStatusBtn, &QToolButton::clicked, this, [this]() {
		if (!m_debugServer || !m_graphModel)
			return;
		if (const auto paused = m_debugServer->pausedInstanceForClass(
				m_graphModel->document().className,
				m_debugFilterInstanceId))
		{
			if (!paused->pausedGraphId.isEmpty() && paused->pausedNodeId != 0)
			{
				onSearchMatchActivated(
					paused->pausedGraphId,
					Core::SearchTargetKind::Node,
					paused->pausedNodeId);
			}
		}
	});

	m_findToggleBtn = new QToolButton(statusBar);
	m_findToggleBtn->setText(QStringLiteral("Find"));
	m_findToggleBtn->setCheckable(true);
	m_findToggleBtn->setChecked(false);
	m_findToggleBtn->setAutoRaise(true);
	m_findToggleBtn->setProperty("lgCompact", true);
	m_findToggleBtn->setFixedHeight(20);
	m_findToggleBtn->setToolTip(QStringLiteral("Toggle Find in Blueprint (Ctrl+F)"));
	connect(m_findToggleBtn, &QToolButton::toggled, this, [this](bool checked) {
		setSearchPanelVisible(checked);
		if (checked && m_searchPanel)
			m_searchPanel->focusSearchInput();
	});

	m_logToggleBtn = new QToolButton(statusBar);
	m_logToggleBtn->setText(QStringLiteral("Log"));
	m_logToggleBtn->setCheckable(true);
	m_logToggleBtn->setChecked(false);
	m_logToggleBtn->setAutoRaise(true);
	m_logToggleBtn->setProperty("lgCompact", true);
	m_logToggleBtn->setFixedHeight(20);
	m_logToggleBtn->setToolTip(QStringLiteral("Toggle Compile / Output Log"));
	connect(m_logToggleBtn, &QToolButton::toggled, this, &LogicGraphWindow::setOutputLogVisible);

	auto *zoomOutBtn = new QToolButton(statusBar);
	zoomOutBtn->setText(QStringLiteral("-"));
	zoomOutBtn->setAutoRaise(true);
	zoomOutBtn->setProperty("lgIconBtn", true);
	zoomOutBtn->setFixedSize(20, 20);

	auto *zoomResetBtn = new QToolButton(statusBar);
	zoomResetBtn->setText(QStringLiteral("100%"));
	zoomResetBtn->setAutoRaise(true);
	zoomResetBtn->setProperty("lgCompact", true);
	zoomResetBtn->setFixedHeight(20);

	auto *zoomInBtn = new QToolButton(statusBar);
	zoomInBtn->setText(QStringLiteral("+"));
	zoomInBtn->setAutoRaise(true);
	zoomInBtn->setProperty("lgIconBtn", true);
	zoomInBtn->setFixedSize(20, 20);

	auto *zoomFitBtn = new QToolButton(statusBar);
	zoomFitBtn->setText(QStringLiteral("Fit"));
	zoomFitBtn->setAutoRaise(true);
	zoomFitBtn->setProperty("lgCompact", true);
	zoomFitBtn->setFixedHeight(20);

	m_zoomLabel = new QLabel(QStringLiteral("100%"), statusBar);
	m_zoomLabel->setFixedWidth(44);
	m_zoomLabel->setAlignment(Qt::AlignCenter);
	m_zoomLabel->setProperty("lgRole", QStringLiteral("zoom"));

	connect(zoomOutBtn, &QToolButton::clicked, m_view, &QtNodes::GraphicsView::scaleDown);
	connect(zoomInBtn, &QToolButton::clicked, m_view, &QtNodes::GraphicsView::scaleUp);
	connect(zoomResetBtn, &QToolButton::clicked, this, [this]() {
		if (m_view)
			m_view->setupScale(1.0);
	});
	connect(zoomFitBtn, &QToolButton::clicked, this, &LogicGraphWindow::onFitView);
	connect(m_view, &QtNodes::GraphicsView::scaleChanged, this, &LogicGraphWindow::updateZoomLabel);

	statusLayout->addWidget(m_statusLabel, 1);
	statusLayout->addWidget(m_debugStatusBtn);
	statusLayout->addWidget(m_findToggleBtn);
	statusLayout->addWidget(m_logToggleBtn);
	statusLayout->addWidget(zoomOutBtn);
	statusLayout->addWidget(m_zoomLabel);
	statusLayout->addWidget(zoomInBtn);
	statusLayout->addWidget(zoomResetBtn);
	statusLayout->addWidget(zoomFitBtn);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(toolbar);
	layout->addWidget(mainSplitter, 1);
	layout->addWidget(statusBar);

	// Signal wiring
	connect(m_palette, &NodePaletteWidget::nodeDoubleClicked, this, &LogicGraphWindow::onSpawnNodeAtCenter);
	connect(m_palette, &NodePaletteWidget::blueprintDoubleClicked, this, &LogicGraphWindow::onGraphFileDropped);
	connect(m_palette, &NodePaletteWidget::newBlueprintRequested, this, &LogicGraphWindow::onCreateNewGraphAsset);
	connect(m_palette, &NodePaletteWidget::scriptDoubleClicked, this, &LogicGraphWindow::onScriptDoubleClicked);
	connect(m_palette, &NodePaletteWidget::indexProjectRequested, this, &LogicGraphWindow::onIndexProjectCSharp);
	connect(m_view, &LogicGraphView::nodeTypeDropped, this, &LogicGraphWindow::onNodeTypeDropped);
	connect(m_view, &LogicGraphView::variableDropped, this, &LogicGraphWindow::onVariableDropped);
	connect(m_view, &LogicGraphView::functionDropped, this, &LogicGraphWindow::onFunctionDropped);
	connect(m_view, &LogicGraphView::eventDispatcherDropped, this, &LogicGraphWindow::onEventDispatcherDropped);
	connect(m_view, &LogicGraphView::draftConnectionDroppedOnCanvas, this, &LogicGraphWindow::onDraftConnectionDropped);
	connect(m_view, &LogicGraphView::connectionDoubleClicked, this, &LogicGraphWindow::onConnectionDoubleClicked);
	connect(m_view, &LogicGraphView::deleteSelectionRequested, this, &LogicGraphWindow::onDeleteSelected);
	connect(m_view, &LogicGraphView::selectionContextMenuRequested, this, &LogicGraphWindow::onSelectionContextMenu);
	connect(m_view, &LogicGraphView::dragGestureBoundary, m_graphModel.get(), &Editor::BlueprintGraphModel::breakUndoMerge);
	connect(m_view, &LogicGraphView::csharpFilesDropped, this, &LogicGraphWindow::onCSharpFilesDropped);
	connect(m_view, &LogicGraphView::graphFileDropped, this, &LogicGraphWindow::onGraphFileDropped);
	connect(m_scene, &Editor::BlueprintGraphicsScene::pasteRequested, this, [this](const QPointF &pos) {
		onPasteClipboardAt(pos, true);
	});

	connect(m_myBlueprint, &Editor::MyBlueprintPanel::variableSelected, m_detailsPanel, &Editor::DetailsPanel::inspectVariable);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::variableDoubleClicked, this, &LogicGraphWindow::onVariableDoubleClicked);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::functionSelected, m_detailsPanel, &Editor::DetailsPanel::inspectFunction);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::functionOpenRequested, this, &LogicGraphWindow::onSwitchActiveGraph);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::eventDispatcherSelected, m_detailsPanel, &Editor::DetailsPanel::inspectEventDispatcher);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::eventDispatcherDoubleClicked, this, &LogicGraphWindow::onEventDispatcherDoubleClicked);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::classSettingsRequested, m_detailsPanel, &Editor::DetailsPanel::inspectClassSettings);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::findVariableReferencesRequested, this, &LogicGraphWindow::onFindVariableReferences);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::findFunctionReferencesRequested, this, &LogicGraphWindow::onFindFunctionReferences);
	connect(m_myBlueprint, &Editor::MyBlueprintPanel::findEventDispatcherReferencesRequested, this, &LogicGraphWindow::onFindEventDispatcherReferences);
	connect(m_detailsPanel, &Editor::DetailsPanel::compileRequested, this, &LogicGraphWindow::onCompileBlueprint);
	connect(m_detailsPanel, &Editor::DetailsPanel::attachRequested, this, &LogicGraphWindow::onAttachToSelectedNodes);
	connect(m_searchPanel, &Editor::BlueprintSearchPanel::matchActivated, this, &LogicGraphWindow::onSearchMatchActivated);
	connect(m_searchPanel, &Editor::BlueprintSearchPanel::closeRequested, this, [this]() {
		setSearchPanelVisible(false);
	});
	connect(m_compileOutput, &Editor::CompileOutputPanel::diagnosticActivated, this, &LogicGraphWindow::onDiagnosticActivated);
	connect(m_compileOutput, &Editor::CompileOutputPanel::closeRequested, this, [this]() {
		setOutputLogVisible(false);
	});

	connect(m_scene, &QtNodes::BasicGraphicsScene::nodeSelected, m_detailsPanel, &Editor::DetailsPanel::inspectNode);
	connect(m_scene, &Editor::BlueprintGraphicsScene::commentBoxSelected, m_detailsPanel, &Editor::DetailsPanel::inspectCommentBox);
	connect(m_scene, &QGraphicsScene::selectionChanged, this, [this]() {
		if (m_scene &&
			!m_scene->isRebuildingPorts() &&
			m_scene->selectedNodes().empty() &&
			m_scene->selectedCommentIds().empty() &&
			m_graphModel)
		{
			if (m_graphModel->activeGraph().isEventGraph)
				m_detailsPanel->inspectClassSettings();
			else
				m_detailsPanel->inspectFunction(m_graphModel->activeGraphId());
		}
	});

	connect(&m_graphModel->undoStack(), &QUndoStack::cleanChanged, this, [this](bool clean) {
		if (!m_suppressDirtyTracking)
			markDirty(m_forceDirtyUntilSave || !clean);
	});

	connect(m_graphModel.get(), &QtNodes::AbstractGraphModel::nodeCreated, this, [this](QtNodes::NodeId) {
		updateStatusBar();
	});
	connect(m_graphModel.get(), &QtNodes::AbstractGraphModel::nodeDeleted, this, [this](QtNodes::NodeId) {
		updateStatusBar();
	});
	connect(m_graphModel.get(), &Editor::BlueprintGraphModel::documentMetaChanged, this, [this]() {
		updateWindowTitle();
		updateStatusBar();
		syncBreakpointsToDebugServer();
		refreshDebugUiState();
	});
	connect(m_graphModel.get(), &Editor::BlueprintGraphModel::breakpointsChanged, this, [this]() {
		syncBreakpointsToDebugServer();
		if (m_scene)
			m_scene->update();
	});
	if (m_debugServer)
	{
		connect(m_debugServer.get(), &Editor::BlueprintDebugServer::instancesChanged, this, &LogicGraphWindow::refreshDebugUiState);
		connect(m_debugServer.get(), &Editor::BlueprintDebugServer::executionTraced, this, &LogicGraphWindow::onDebugExecutionTraced);
		connect(m_debugServer.get(), &Editor::BlueprintDebugServer::executionPaused, this, &LogicGraphWindow::onDebugExecutionPaused);
		connect(m_debugServer.get(), &Editor::BlueprintDebugServer::executionResumed, this, &LogicGraphWindow::onDebugExecutionResumed);
	}
	connect(m_graphModel.get(), &Editor::BlueprintGraphModel::graphsChanged, this, [this]() {
		rebuildGraphTabs();
	});
	connect(m_graphModel.get(), &Editor::BlueprintGraphModel::activeGraphChanged, this, [this](const QString &) {
		rebuildGraphTabs();
		updateStatusBar();
	});
	connect(m_graphTabs, &QTabBar::currentChanged, this, [this](int index) {
		if (index >= 0)
			onSwitchActiveGraph(m_graphTabs->tabData(index).toString());
	});

	// Editor keyboard shortcuts (Undo/Redo handled via qApp eventFilter below to preempt UNIGINE MainWindow)
	auto *saveSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_S), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(saveSc, &QShortcut::activated, this, &LogicGraphWindow::onSaveGraph);
	auto *saveAsSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(saveAsSc, &QShortcut::activated, this, &LogicGraphWindow::onSaveGraphAs);
	auto *compileF7Sc = new QShortcut(QKeySequence(Qt::Key_F7), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(compileF7Sc, &QShortcut::activated, this, &LogicGraphWindow::onCompileBlueprint);
	auto *compileCtrlBSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_B), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(compileCtrlBSc, &QShortcut::activated, this, &LogicGraphWindow::onCompileBlueprint);
	auto *findSc = new QShortcut(QKeySequence::Find, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(findSc, &QShortcut::activated, this, &LogicGraphWindow::onOpenFindInBlueprint);
	auto *copySc = new QShortcut(QKeySequence::Copy, m_view, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(copySc, &QShortcut::activated, this, &LogicGraphWindow::onCopySelected);
	auto *cutSc = new QShortcut(QKeySequence::Cut, m_view, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(cutSc, &QShortcut::activated, this, &LogicGraphWindow::onCutSelected);
	auto *pasteSc = new QShortcut(QKeySequence::Paste, m_view, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(pasteSc, &QShortcut::activated, this, &LogicGraphWindow::onPasteClipboard);
	auto *dupSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_D), m_view, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(dupSc, &QShortcut::activated, this, &LogicGraphWindow::onDuplicateSelectedNodes);
	auto *frameSc = new QShortcut(QKeySequence(Qt::Key_F), m_view, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(frameSc, &QShortcut::activated, this, &LogicGraphWindow::onFrameSelectionOrFit);
	auto *commentSc = new QShortcut(QKeySequence(Qt::Key_C), m_view, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(commentSc, &QShortcut::activated, this, &LogicGraphWindow::onAddCommentBox);
	auto *bpSc = new QShortcut(QKeySequence(Qt::Key_F9), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(bpSc, &QShortcut::activated, this, &LogicGraphWindow::onToggleBreakpointSelected);
	m_debugContinueShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	m_debugContinueShortcut->setEnabled(false);
	connect(m_debugContinueShortcut, &QShortcut::activated, this, &LogicGraphWindow::onDebugContinue);
	m_debugStepShortcut = new QShortcut(QKeySequence(Qt::Key_F10), this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	m_debugStepShortcut->setEnabled(false);
	connect(m_debugStepShortcut, &QShortcut::activated, this, &LogicGraphWindow::onDebugStep);

	m_pendingAttachTimeout = new QTimer(this);
	m_pendingAttachTimeout->setSingleShot(true);
	connect(m_pendingAttachTimeout, &QTimer::timeout, this, [this]() {
		if (!m_pendingAttachClassName.isEmpty())
		{
			if (m_compileOutput)
			{
				m_compileOutput->appendStatusMessage(
					QStringLiteral("[Scene] Timed out waiting for UNIGINE to compile '%1'. Check Editor console for C# errors, then click Attach again.")
						.arg(m_pendingAttachClassName),
					true);
			}
			clearPendingAttach();
		}
	});

	if (UnigineEditor::Selection *sel = UnigineEditor::Selection::instance())
		connect(sel, &UnigineEditor::Selection::changed, this, &LogicGraphWindow::updateSceneSelectionActions);

	auto scheduleSceneAndAssetSync = [this]() {
		QTimer::singleShot(0, this, [this]() {
			if (m_palette)
			{
				m_palette->refreshProjectBlueprints();
				m_palette->refreshProjectScripts();
			}
			if (m_detailsPanel)
				m_detailsPanel->refresh();
			tryCompletePendingAttach();
		});
	};

	Unigine::Properties::getEventCreated().connect(
		m_unigineConnections,
		[scheduleSceneAndAssetSync](const Unigine::PropertyPtr &) {
			scheduleSceneAndAssetSync();
		});

	if (UnigineEditor::AssetManager::isInitialized())
	{
		UnigineEditor::AssetManager::getEventProcessEnd().connect(
			m_unigineConnections,
			[scheduleSceneAndAssetSync]() {
				scheduleSceneAndAssetSync();
			});
		UnigineEditor::AssetManager::getEventAssetAdded().connect(
			m_unigineConnections,
			[this](const char *vpath) {
				if (!vpath)
					return;
				const QString s = QString::fromUtf8(vpath);
				if (!s.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) &&
					!s.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive))
				{
					return;
				}
				QTimer::singleShot(0, this, [this]() {
					if (m_palette)
					{
						m_palette->refreshProjectBlueprints();
						m_palette->refreshProjectScripts();
					}
					tryCompletePendingAttach();
				});
			});
		UnigineEditor::AssetManager::getEventAssetRemoved().connect(
			m_unigineConnections,
			[this](const char *vpath) {
				if (!vpath)
					return;
				const QString s = QString::fromUtf8(vpath);
				if (!s.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) &&
					!s.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive))
				{
					return;
				}
				QTimer::singleShot(0, this, [this]() {
					if (m_palette)
					{
						m_palette->refreshProjectBlueprints();
						m_palette->refreshProjectScripts();
					}
				});
			});
		UnigineEditor::AssetManager::getEventAssetMoved().connect(
			m_unigineConnections,
			[this](const char *, const char *) {
				QTimer::singleShot(0, this, [this]() {
					if (m_palette)
					{
						m_palette->refreshProjectBlueprints();
						m_palette->refreshProjectScripts();
					}
				});
			});
	}

	rebuildGraphTabs();
	updateWindowTitle();
	updateSceneSelectionActions();
	updateStatusBar();
	updateZoomLabel(m_view->getScale());

	if (qApp)
		qApp->installEventFilter(this);
}

LogicGraphWindow::~LogicGraphWindow()
{
	if (qApp)
		qApp->removeEventFilter(this);
	if (m_debugRepaintTimer)
		m_debugRepaintTimer->stop();
	if (m_debugServer)
	{
		m_debugServer->disconnect(this);
		m_debugServer->stop();
		m_debugServer.reset();
	}
	m_unigineConnections.disconnectAll();
	if (UnigineEditor::Selection *sel = UnigineEditor::Selection::instance())
		disconnect(sel, nullptr, this, nullptr);
	if (m_pendingAttachTimeout)
		m_pendingAttachTimeout->stop();
	if (m_indexerProcess)
	{
		m_indexerProcess->disconnect(this);
		if (m_indexerProcess->state() != QProcess::NotRunning)
		{
			m_indexerProcess->kill();
			m_indexerProcess->waitForFinished(1000);
		}
		delete m_indexerProcess;
		m_indexerProcess = nullptr;
	}
	if (m_graphTabs)
		m_graphTabs->disconnect(this);
	if (m_scene)
	{
		m_scene->blockSignals(true);
		m_scene->disconnect(this);
	}
	if (m_graphModel)
	{
		m_graphModel->blockSignals(true);
		m_graphModel->disconnect();
	}

	if (m_detailsPanel)
		m_detailsPanel->detachModel();
	if (m_searchPanel)
		m_searchPanel->detachModel();
	if (m_myBlueprint)
		m_myBlueprint->detachModel();
	if (m_palette)
		m_palette->detachModel();

	if (m_view)
		m_view->setScene(nullptr);

	if (m_graphModel)
		m_graphModel->clearUndoHistory();

	if (m_scene)
	{
		m_scene->undoStack().clear();
		m_scene->clearScene();
		delete m_scene;
		m_scene = nullptr;
	}

	delete m_detailsPanel;
	m_detailsPanel = nullptr;
	delete m_searchPanel;
	m_searchPanel = nullptr;
	delete m_myBlueprint;
	m_myBlueprint = nullptr;
	delete m_palette;
	m_palette = nullptr;
	delete m_compileOutput;
	m_compileOutput = nullptr;

	m_graphModel.reset();
}

bool LogicGraphWindow::eventFilter(QObject *watched, QEvent *event)
{
	if (!event || !m_graphModel || !isVisible())
		return QWidget::eventFilter(watched, event);

	const QEvent::Type type = event->type();
	if (type != QEvent::ShortcutOverride && type != QEvent::KeyPress)
		return QWidget::eventFilter(watched, event);

	if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
		return QWidget::eventFilter(watched, event);

	QWidget *fw = QApplication::focusWidget();
	if (!fw || (fw != this && !this->isAncestorOf(fw)))
		return QWidget::eventFilter(watched, event);

	if (qobject_cast<QLineEdit *>(fw) ||
		qobject_cast<QTextEdit *>(fw) ||
		qobject_cast<QPlainTextEdit *>(fw) ||
		qobject_cast<QAbstractSpinBox *>(fw))
	{
		return QWidget::eventFilter(watched, event);
	}
	if (const auto *cb = qobject_cast<QComboBox *>(fw); cb && cb->isEditable())
		return QWidget::eventFilter(watched, event);

	auto *ke = static_cast<QKeyEvent *>(event);
	const Qt::KeyboardModifiers mods = ke->modifiers() &
		(Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
	const quint32 vk = ke->nativeVirtualKey();
	const bool isZ = (ke->key() == Qt::Key_Z || vk == 0x5Au);
	const bool isY = (ke->key() == Qt::Key_Y || vk == 0x59u);

	const bool isUndo = (mods == Qt::ControlModifier && isZ);
	const bool isRedo = (mods == Qt::ControlModifier && isY) ||
		(mods == (Qt::ControlModifier | Qt::ShiftModifier) && isZ);

	if (!isUndo && !isRedo)
		return QWidget::eventFilter(watched, event);

	if (type == QEvent::ShortcutOverride)
	{
		ke->accept();
		return true;
	}

	if (isUndo)
		m_graphModel->undoStack().undo();
	else
		m_graphModel->undoStack().redo();

	ke->accept();
	return true;
}

QString LogicGraphWindow::resolvedProjectDataDir() const
{
	if (Unigine::Engine *engine = Unigine::Engine::get())
	{
		const QString rawData = QString::fromUtf8(engine->getDataPath());
		const QString rawApp = QString::fromUtf8(engine->getAppPath());
		if (!rawData.isEmpty())
		{
			QFileInfo fi(rawData);
			if (fi.isAbsolute() && fi.isDir())
				return fi.absoluteFilePath();
			if (!rawApp.isEmpty())
			{
				const QString combined = QDir(rawApp).cleanPath(QDir(rawApp).filePath(rawData));
				if (QDir(combined).exists())
					return QFileInfo(combined).absoluteFilePath();
			}
		}
		if (!rawApp.isEmpty())
		{
			const QString fallback = QDir(rawApp).cleanPath(QDir(rawApp).filePath(QStringLiteral("../data")));
			if (QDir(fallback).exists())
				return QFileInfo(fallback).absoluteFilePath();
		}
	}
	const Unigine::String dataRoot = Unigine::FileSystem::getAbsolutePath("");
	if (!dataRoot.empty())
		return QFileInfo(QString::fromUtf8(dataRoot.get())).absoluteFilePath();
	return QDir::currentPath();
}

QStringList LogicGraphWindow::discoverCatalogDirectories() const
{
	QStringList dirs;
	auto addIfExists = [&](const QString &candidate) {
		if (candidate.isEmpty())
			return;
		const QString abs = QDir(candidate).absolutePath();
		if (QDir(abs).exists() && !dirs.contains(abs))
			dirs << abs;
	};

	const QString modDir = currentModuleDirectory();
	if (!modDir.isEmpty())
		addIfExists(QDir(modDir).filePath(QStringLiteral("catalogs")));

	const QString dataDir = resolvedProjectDataDir();
	if (!dataDir.isEmpty())
		addIfExists(QDir(dataDir).filePath(QStringLiteral("logic_graphs/catalogs")));

	addIfExists(QDir(defaultGraphsDirectory()).filePath(QStringLiteral("catalogs")));
	return dirs;
}

QString LogicGraphWindow::defaultGraphsDirectory() const
{
	if (!m_currentFilePath.isEmpty())
		return QFileInfo(m_currentFilePath).absolutePath();

	const QString dataGraphs = QDir(resolvedProjectDataDir()).filePath(QStringLiteral("logic_graphs"));
	if (QDir(dataGraphs).exists())
		return dataGraphs;

	const Unigine::String graphsAbs = Unigine::FileSystem::getAbsolutePath("logic_graphs");
	if (!graphsAbs.empty())
	{
		const QString qDir = QString::fromUtf8(graphsAbs.get());
		if (QDir(qDir).exists())
			return qDir;
	}

	return resolvedProjectDataDir();
}

void LogicGraphWindow::onNewGraph()
{
	if (!confirmDiscardChanges())
		return;
	clearPendingAttach();
	m_suppressDirtyTracking = true;
	m_forceDirtyUntilSave = false;
	m_graphModel->clearDocument();
	m_compileOutput->clear();
	m_currentFilePath.clear();
	m_lastCompiledCsVirtualPath.clear();
	m_suppressDirtyTracking = false;
	markDirty(false);
	updateStatusBar();
}

void LogicGraphWindow::onCreateNewGraphAsset()
{
	if (!confirmDiscardChanges())
		return;

	const QString startDir = QDir(defaultGraphsDirectory()).filePath(QStringLiteral("NewBlueprintComponent.ugraph"));
	QString filePath = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Create UNIGINE Blueprint Graph"),
		startDir,
		QStringLiteral("UNIGINE Logic Graph (*.ugraph)"));
	if (filePath.isEmpty())
		return;

	if (!filePath.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive))
		filePath += QStringLiteral(".ugraph");

	clearPendingAttach();
	Core::BlueprintDocument freshDoc;
	freshDoc.className = sanitizeClassNameFromFile(filePath);
	freshDoc.outputDirectory = Editor::UnigineBridge::toVirtualAssetPath(QFileInfo(filePath).absolutePath());

	m_suppressDirtyTracking = true;
	m_forceDirtyUntilSave = false;
	m_compileOutput->clear();
	m_graphModel->loadDocument(std::move(freshDoc));
	m_lastCompiledCsVirtualPath.clear();
	m_suppressDirtyTracking = false;

	if (!saveToFile(filePath))
	{
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to create graph:\n%1").arg(filePath));
		markDirty(true);
		return;
	}

	if (m_compileOutput)
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Asset] Created Blueprint '%1' (%2)").arg(QFileInfo(filePath).fileName(), m_graphModel->document().className));
	}
}

void LogicGraphWindow::onOpenGraph()
{
	if (!confirmDiscardChanges())
		return;

	const QString filePath = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Open Blueprint Graph"),
		defaultGraphsDirectory(),
		QStringLiteral("UNIGINE Logic Graph (*.ugraph *.json);;All Files (*.*)"));

	if (filePath.isEmpty())
		return;

	if (!loadFromFile(filePath))
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to load graph:\n%1").arg(filePath));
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
		? QDir(defaultGraphsDirectory()).filePath(m_graphModel->document().className + QStringLiteral(".ugraph"))
		: m_currentFilePath;

	QString filePath = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Save Blueprint Graph"),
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
			if (layer[v] < layer[u] + 1)
			{
				layer[v] = layer[u] + 1;
				if (--inDegree[v] == 0)
					q.push(v);
			}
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

	{
		Editor::ScopedUndoTransaction tx(m_graphModel.get(), QStringLiteral("Auto Layout"));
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
	}

	onFitView();
}

void LogicGraphWindow::onSpawnDemoBlueprint()
{
	if (!confirmDiscardChanges())
		return;
	clearPendingAttach();
	m_suppressDirtyTracking = true;
	m_forceDirtyUntilSave = false;
	m_currentFilePath.clear();
	m_lastCompiledCsVirtualPath.clear();
	m_compileOutput->clear();
	m_graphModel->loadDocument(buildDemoBlueprintDocument());
	m_suppressDirtyTracking = false;
	markDirty(false);
	onFitView();
	updateStatusBar();
}

void LogicGraphWindow::onCompileBlueprint()
{
	if (!m_graphModel)
		return;

	Codegen::CompileOptions opts;
	opts.enableDebugInstrumentation = (m_debugModeAction && m_debugModeAction->isChecked());
	opts.debugPort = (m_debugServer && m_debugServer->isListening())
		? m_debugServer->serverPort()
		: Editor::BlueprintDebugServer::kDefaultDebugPort;

	const Codegen::CSharpComponentBackend backend;
	const Codegen::CompileResult result = backend.compile(
		m_graphModel->document(),
		m_graphModel->types(),
		m_graphModel->catalog(),
		opts);

	m_graphModel->applyCompileDiagnostics(result.diagnostics);

	if (!result.ok)
	{
		m_compileOutput->setCompileResult(result);
		updateLogToggleText();
		setOutputLogVisible(true);
		Unigine::Log::error("[LogicGraph] Compile failed for '%s' (%d issue(s)).\n",
			result.fileName.toUtf8().constData(),
			static_cast<int>(result.diagnostics.size()));
		return;
	}

	QString outDir;
	const QString configuredOut = m_graphModel->document().outputDirectory.trimmed();
	if (!configuredOut.isEmpty())
	{
		if (QFileInfo(configuredOut).isAbsolute())
			outDir = configuredOut;
		else
			outDir = QDir(resolvedProjectDataDir()).filePath(configuredOut);
	}
	else if (!m_currentFilePath.isEmpty())
	{
		outDir = QFileInfo(m_currentFilePath).absolutePath();
	}
	else
	{
		outDir = defaultGraphsDirectory();
	}

	const QString targetPath = QDir(outDir).filePath(result.fileName);
	QDir().mkpath(outDir);

	QFile f(targetPath);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
	{
		QMessageBox::warning(this, QStringLiteral("Compile Blueprint"), QStringLiteral("Cannot write output file:\n%1").arg(targetPath));
		return;
	}
	QTextStream ts(&f);
	ts.setEncoding(QStringConverter::Utf8);
	ts << result.generatedCode;
	f.close();

	m_lastCompiledCsVirtualPath = Editor::UnigineBridge::toVirtualAssetPath(targetPath);
	const bool notified = Editor::UnigineBridge::notifyAssetSaved(targetPath);

	if (const Unigine::PropertyPtr existingProp = Editor::UnigineBridge::findCompiledComponentProperty(
			m_graphModel->document().className,
			m_lastCompiledCsVirtualPath,
			m_graphModel->document().propertyGuid))
	{
		const QString propGuid = QString::fromUtf8(existingProp->getGUID().makeString().get());
		if (!propGuid.isEmpty() && m_graphModel->document().propertyGuid != propGuid)
		{
			m_suppressDirtyTracking = true;
			m_graphModel->setPropertyGuid(propGuid);
			m_suppressDirtyTracking = false;
		}
	}

	if (m_pendingAttachClassName == m_graphModel->document().className)
	{
		m_pendingAttachCsVirtualPath = m_lastCompiledCsVirtualPath;
		tryCompletePendingAttach();
	}

	m_compileOutput->setCompileResult(result, targetPath);
	updateLogToggleText();
	setOutputLogVisible(true);
	if (notified)
		m_compileOutput->appendStatusMessage(QStringLiteral("[Asset] Synced %1 with UNIGINE AssetManager").arg(m_lastCompiledCsVirtualPath));
	if (opts.enableDebugInstrumentation)
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Debug] Instrumented build active (TCP loopback port %1). Press Play in UNIGINE Editor to trace.")
				.arg(opts.debugPort));
	}
	syncBreakpointsToDebugServer();
	m_graphModel->clearDebugTraceState();
	refreshDebugUiState();
	if (m_palette)
		m_palette->refreshProjectScripts();
	if (m_detailsPanel)
		m_detailsPanel->refresh();

	Unigine::Log::message("[LogicGraph] Compiled '%s' -> %s\n",
		result.fileName.toUtf8().constData(),
		targetPath.toUtf8().constData());
}

void LogicGraphWindow::onAttachToSelectedNodes()
{
	if (!m_graphModel)
		return;

	const std::vector<int> nodeIds = Editor::UnigineBridge::selectedSceneNodeIds();
	if (nodeIds.empty())
	{
		if (m_compileOutput)
		{
			m_compileOutput->appendStatusMessage(
				QStringLiteral("[Scene] Select one or more nodes in World Hierarchy or Viewport first."),
				true);
			setOutputLogVisible(true);
		}
		return;
	}

	const auto &doc = m_graphModel->document();
	if (const Unigine::PropertyPtr prop = Editor::UnigineBridge::findCompiledComponentProperty(
			doc.className,
			m_lastCompiledCsVirtualPath,
			doc.propertyGuid))
	{
		const QString propGuid = QString::fromUtf8(prop->getGUID().makeString().get());
		if (!propGuid.isEmpty() && doc.propertyGuid != propGuid)
		{
			m_suppressDirtyTracking = true;
			m_graphModel->setPropertyGuid(propGuid);
			m_suppressDirtyTracking = false;
		}

		const auto res = Editor::UnigineBridge::attachPropertyToNodes(prop, nodeIds);
		if (m_compileOutput)
		{
			if (!res.ok)
			{
				m_compileOutput->appendStatusMessage(QStringLiteral("[Scene] Attach failed: %1").arg(res.error), true);
			}
			else if (res.attachedCount > 0)
			{
				m_compileOutput->appendStatusMessage(
					QStringLiteral("[Scene] Attached '%1' to %2 node(s): %3")
						.arg(doc.className)
						.arg(res.attachedCount)
						.arg(res.attachedNodeNames.join(QStringLiteral(", "))));
			}
			else
			{
				m_compileOutput->appendStatusMessage(
					QStringLiteral("[Scene] '%1' is already attached to selected node(s).").arg(doc.className));
			}
		}
		return;
	}

	m_pendingAttachClassName = doc.className;
	m_pendingAttachCsVirtualPath = m_lastCompiledCsVirtualPath;
	m_pendingAttachNodeIds = nodeIds;
	if (m_pendingAttachTimeout)
		m_pendingAttachTimeout->start(60000);

	if (m_compileOutput)
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Scene] Compiling '%1' and waiting for UNIGINE C# compilation before attaching to %2 node(s)...")
				.arg(doc.className)
				.arg(nodeIds.size()));
		setOutputLogVisible(true);
	}
	onCompileBlueprint();
}

void LogicGraphWindow::onOpenSelectedEditorAsset()
{
	const QString path = Editor::UnigineBridge::selectedBlueprintAssetPathFromEditor();
	if (path.isEmpty())
		return;
	onGraphFileDropped(path);
}

void LogicGraphWindow::onReloadCatalogs()
{
	const int count = m_graphModel->reloadExternalCatalogs(discoverCatalogDirectories());
	updateStatusBar();
	Unigine::Log::message("[LogicGraph] Reloaded %d external catalog file(s) (%d total nodes).\n",
		count,
		static_cast<int>(m_graphModel->catalog().allNodes().size()));
}

void LogicGraphWindow::onIndexProjectCSharp()
{
	if (m_indexerProcess && m_indexerProcess->state() != QProcess::NotRunning)
	{
		m_compileOutput->appendStatusMessage(QStringLiteral("[Indexer] Project C# indexing is already running..."));
		return;
	}

	const QString modDir = currentModuleDirectory();
	const QString indexerDll = modDir.isEmpty()
		? QString()
		: QDir(modDir).filePath(QStringLiteral("tools/UnigineApiIndexer/UnigineApiIndexer.dll"));
	if (indexerDll.isEmpty() || !QFileInfo::exists(indexerDll))
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Indexer] UnigineApiIndexer.dll not found at '%1'. Re-run scripts/deploy.ps1.").arg(indexerDll),
			true);
		return;
	}

	Unigine::Engine *engine = Unigine::Engine::get();
	if (!engine)
		return;
	const QString appDir = QDir(QString::fromUtf8(engine->getAppPath())).absolutePath();

	QString engineAsmPath;
	for (const char *candidate : {"UnigineSharp_double_x64.dll", "UnigineSharp_double_x64d.dll", "UnigineSharp_x64.dll", "UnigineSharp_x64d.dll"})
	{
		const QString p = QDir(appDir).filePath(QString::fromLatin1(candidate));
		if (QFileInfo::exists(p))
		{
			engineAsmPath = p;
			break;
		}
	}
	if (engineAsmPath.isEmpty())
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Indexer] UnigineSharp*.dll not found in '%1'.").arg(appDir),
			true);
		return;
	}

	QString projAsmPath;
	const QDir appQDir(appDir);
	for (const QFileInfo &rc : appQDir.entryInfoList({QStringLiteral("*.runtimeconfig.json")}, QDir::Files))
	{
		const QString base = rc.fileName().chopped(QStringLiteral(".runtimeconfig.json").size());
		if (base.startsWith(QStringLiteral("Unigine"), Qt::CaseInsensitive) ||
			base.startsWith(QStringLiteral("Editor"), Qt::CaseInsensitive) ||
			base.startsWith(QStringLiteral("cspropgen"), Qt::CaseInsensitive) ||
			base.startsWith(QStringLiteral("dotnet"), Qt::CaseInsensitive))
		{
			continue;
		}
		const QString candidateDll = appQDir.filePath(base + QStringLiteral(".dll"));
		if (QFileInfo::exists(candidateDll))
		{
			projAsmPath = candidateDll;
			break;
		}
	}
	if (projAsmPath.isEmpty())
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Indexer] Project .NET assembly not found in '%1'. Build the C# project first.").arg(appDir),
			true);
		return;
	}

	const QString catalogOutDir = QDir(resolvedProjectDataDir()).filePath(QStringLiteral("logic_graphs/catalogs"));
	QDir().mkpath(catalogOutDir);
	const QString outJsonPath = QDir(catalogOutDir).filePath(QStringLiteral("project_api.json"));

	if (m_indexerProcess)
	{
		m_indexerProcess->deleteLater();
		m_indexerProcess = nullptr;
	}
	m_indexerProcess = new QProcess(this);
	m_indexerProcess->setProcessChannelMode(QProcess::MergedChannels);

	connect(m_indexerProcess, &QProcess::finished, this, [this, outJsonPath](int exitCode, QProcess::ExitStatus exitStatus) {
		const QString output = m_indexerProcess ? QString::fromUtf8(m_indexerProcess->readAllStandardOutput()).trimmed() : QString();
		if (exitStatus == QProcess::NormalExit && exitCode == 0)
		{
			if (!output.isEmpty())
			{
				m_compileOutput->appendStatusMessage(QStringLiteral("[Indexer] ") + output);
				Unigine::Log::message("[LogicGraph] %s\n", output.toUtf8().constData());
			}
			onReloadCatalogs();
			if (m_palette)
				m_palette->refreshProjectScripts();
		}
		else
		{
			const QString msg = QStringLiteral("[Indexer] Failed (exit %1): %2")
				.arg(exitCode)
				.arg(output.isEmpty() ? outJsonPath : output);
			m_compileOutput->appendStatusMessage(msg, true);
			Unigine::Log::error("[LogicGraph] %s\n", msg.toUtf8().constData());
		}
	});

	setOutputLogVisible(true);
	m_compileOutput->appendStatusMessage(QStringLiteral("[Indexer] Scanning %1...").arg(QFileInfo(projAsmPath).fileName()));
	m_indexerProcess->start(
		QStringLiteral("dotnet"),
		{
			QStringLiteral("exec"),
			indexerDll,
			QStringLiteral("--assembly"),
			engineAsmPath,
			QStringLiteral("--project-assembly"),
			projAsmPath,
			QStringLiteral("--project-only"),
			QStringLiteral("--out"),
			outJsonPath
		});
}

void LogicGraphWindow::onConnectionDoubleClicked(QtNodes::ConnectionId const &connectionId, const QPointF &scenePos)
{
	if (!m_graphModel)
		return;
	const QtNodes::NodeId rid = m_graphModel->insertRerouteOnConnection(connectionId, scenePos);
	if (rid != QtNodes::InvalidNodeId)
	{
		if (m_scene)
		{
			m_scene->clearSelection();
			if (auto *ngo = m_scene->nodeGraphicsObject(rid))
				ngo->setSelected(true);
		}
		updateStatusBar();
	}
}

void LogicGraphWindow::onAddCommentBox()
{
	if (!m_scene || !m_graphModel)
		return;

	QRectF boxRect;
	const auto selected = m_scene->selectedNodes();
	if (!selected.empty())
	{
		for (QtNodes::NodeGraphicsObject *ngo : selected)
		{
			if (ngo)
				boxRect |= ngo->sceneBoundingRect();
		}
		boxRect = boxRect.adjusted(-36.0, -52.0, 36.0, 36.0);
	}
	else
	{
		const QPointF center = m_view
			? m_view->mapToScene(m_view->viewport()->rect().center())
			: QPointF(0.0, 0.0);
		boxRect = QRectF(center.x() - 200.0, center.y() - 130.0, 400.0, 260.0);
	}

	const quint64 cid = m_graphModel->addCommentBox(
		QStringLiteral("Comment"),
		boxRect.topLeft(),
		boxRect.size(),
		QStringLiteral("#52555C"));
	m_scene->selectCommentBox(cid);
	m_detailsPanel->inspectCommentBox(cid);
}

void LogicGraphWindow::onSpawnNodeAtCenter(const QString &descriptorId)
{
	const QPointF center = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);
	onNodeTypeDropped(descriptorId, center);
}

void LogicGraphWindow::onNodeTypeDropped(const QString &descriptorId, const QPointF &scenePos)
{
	if (descriptorId.isEmpty() || !m_graphModel)
		return;

	const QtNodes::NodeId nid = m_graphModel->addNodeWithProperties(descriptorId, scenePos, {});
	if (nid != QtNodes::InvalidNodeId)
	{
		if (m_scene)
			m_scene->selectItems({nid}, {});
		if (m_detailsPanel)
			m_detailsPanel->inspectNode(nid);
	}
	updateStatusBar();
}

void LogicGraphWindow::spawnVariableAccessMenu(
	const QString &variableId,
	const QPointF &scenePos,
	const QPoint &globalPos)
{
	const Core::VariableDecl *v = m_graphModel->document().findVariable(variableId);
	if (!v)
		return;

	QTimer::singleShot(0, this, [this, variableId, varName = v->name, scenePos, globalPos]() {
		QMenu menu(this);
		QAction *getAct = menu.addAction(QStringLiteral("Get %1").arg(varName));
		QAction *setAct = menu.addAction(QStringLiteral("Set %1").arg(varName));

		QAction *chosen = menu.exec(globalPos);
		if (!chosen || (chosen != getAct && chosen != setAct))
			return;

		QJsonObject props;
		props[QStringLiteral("variableId")] = variableId;
		const QString descId = (chosen == getAct)
			? QStringLiteral("core.var.get")
			: QStringLiteral("core.var.set");
		const QtNodes::NodeId nid = m_graphModel->addNodeWithProperties(descId, scenePos, props);
		if (nid != QtNodes::InvalidNodeId)
			m_detailsPanel->inspectNode(nid);
		updateStatusBar();
	});
}

void LogicGraphWindow::onVariableDropped(const QString &variableId, const QPointF &scenePos)
{
	spawnVariableAccessMenu(variableId, scenePos, QCursor::pos());
}

void LogicGraphWindow::onVariableDoubleClicked(const QString &variableId)
{
	const QPointF center = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);
	spawnVariableAccessMenu(variableId, center, QCursor::pos());
}

void LogicGraphWindow::spawnEventDispatcherMenu(
	const QString &dispatcherId,
	const QPointF &scenePos,
	const QPoint &globalPos)
{
	const Core::EventDispatcherDecl *d = m_graphModel->document().findEventDispatcher(dispatcherId);
	if (!d)
		return;

	QTimer::singleShot(0, this, [this, dispatcherId, dispName = d->name, scenePos, globalPos]() {
		QMenu menu(this);
		QAction *callAct = menu.addAction(QStringLiteral("Call %1").arg(dispName));
		QAction *bindAct = menu.addAction(QStringLiteral("Bind %1").arg(dispName));

		QAction *chosen = menu.exec(globalPos);
		if (!chosen || (chosen != callAct && chosen != bindAct))
			return;

		QJsonObject props;
		props[QStringLiteral("dispatcherId")] = dispatcherId;
		const QString descId = (chosen == callAct)
			? QStringLiteral("core.event.call_dispatcher")
			: QStringLiteral("core.event.bind_dispatcher");
		const QtNodes::NodeId nid = m_graphModel->addNodeWithProperties(descId, scenePos, props);
		if (nid != QtNodes::InvalidNodeId)
			m_detailsPanel->inspectNode(nid);
		updateStatusBar();
	});
}

void LogicGraphWindow::onEventDispatcherDropped(const QString &dispatcherId, const QPointF &scenePos)
{
	spawnEventDispatcherMenu(dispatcherId, scenePos, QCursor::pos());
}

void LogicGraphWindow::onEventDispatcherDoubleClicked(const QString &dispatcherId)
{
	const QPointF center = m_view
		? m_view->mapToScene(m_view->viewport()->rect().center())
		: QPointF(0.0, 0.0);
	spawnEventDispatcherMenu(dispatcherId, center, QCursor::pos());
}

void LogicGraphWindow::onDraftConnectionDropped(
	QtNodes::NodeId srcNodeId,
	QtNodes::PortType srcPortType,
	QtNodes::PortIndex srcPortIndex,
	const QPointF &scenePos,
	const QPoint &globalPos)
{
	if (m_scene)
		m_scene->showContextSensitiveMenu(scenePos, globalPos, srcNodeId, srcPortType, srcPortIndex);
}

void LogicGraphWindow::onCSharpFilesDropped(const QStringList &filePaths, const QPointF &)
{
	if (filePaths.isEmpty())
		return;
	QDesktopServices::openUrl(QUrl::fromLocalFile(filePaths.first()));
}

void LogicGraphWindow::onScriptDoubleClicked(const QString &scriptFilePath)
{
	if (!scriptFilePath.isEmpty())
		QDesktopServices::openUrl(QUrl::fromLocalFile(scriptFilePath));
}

void LogicGraphWindow::onGraphFileDropped(const QString &filePath)
{
	if (filePath.isEmpty())
		return;
	if (!m_currentFilePath.isEmpty() &&
		QFileInfo(filePath).absoluteFilePath() == QFileInfo(m_currentFilePath).absoluteFilePath())
	{
		return;
	}
	if (!confirmDiscardChanges())
		return;
	if (!loadFromFile(filePath))
	{
		QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Failed to load graph:\n%1").arg(filePath));
	}
}

void LogicGraphWindow::onFunctionDropped(const QString &graphId, const QPointF &scenePos)
{
	if (!m_graphModel || graphId.isEmpty())
		return;
	const Core::FunctionGraph *fg = m_graphModel->document().findGraph(graphId);
	if (!fg || fg->isEventGraph)
		return;

	QJsonObject props;
	props[QStringLiteral("graphId")] = fg->id;
	const QtNodes::NodeId nid = m_graphModel->addNodeWithProperties(QStringLiteral("core.func.call"), scenePos, props);
	if (nid != QtNodes::InvalidNodeId)
		m_detailsPanel->inspectNode(nid);
	updateStatusBar();
}

void LogicGraphWindow::onSwitchActiveGraph(const QString &graphId)
{
	if (!m_graphModel || graphId.isEmpty())
		return;
	if (m_graphModel->activeGraphId() == graphId)
		return;

	if (m_scene)
		m_scene->clearSelection();
	if (m_graphModel->setActiveGraph(graphId))
	{
		if (m_graphModel->activeGraph().isEventGraph)
			m_detailsPanel->inspectClassSettings();
		else
			m_detailsPanel->inspectFunction(graphId);
		onFitView();
		updateStatusBar();
	}
}

void LogicGraphWindow::rebuildGraphTabs()
{
	if (!m_graphTabs || !m_graphModel)
		return;

	const bool blocked = m_graphTabs->blockSignals(true);
	while (m_graphTabs->count() > 0)
		m_graphTabs->removeTab(0);

	const QString activeId = m_graphModel->activeGraphId();
	int activeIdx = 0;
	for (const Core::FunctionGraph &fg : m_graphModel->document().graphs)
	{
		QString label = fg.name;
		if (!fg.isEventGraph && fg.isPure)
			label += QStringLiteral(" (Pure)");
		const int idx = m_graphTabs->addTab(label);
		m_graphTabs->setTabData(idx, fg.id);
		if (fg.id == activeId)
			activeIdx = idx;
	}
	if (m_graphTabs->count() > 0)
		m_graphTabs->setCurrentIndex(activeIdx);
	m_graphTabs->blockSignals(blocked);
}

bool LogicGraphWindow::hasValidClipboardPayload() const
{
	return readClipboardPayload().has_value();
}

std::optional<Core::ClipboardPayload> LogicGraphWindow::readClipboardPayload(QByteArray *rawOut) const
{
	const QClipboard *cb = QApplication::clipboard();
	if (!cb)
		return std::nullopt;
	const QMimeData *mime = cb->mimeData();
	if (!mime)
		return std::nullopt;

	const QString fmt = QString::fromLatin1(Core::kClipboardMimeFormat);
	if (mime->hasFormat(fmt))
	{
		const QByteArray bytes = mime->data(fmt);
		if (auto parsed = Core::parseClipboardJson(bytes))
		{
			if (rawOut)
				*rawOut = bytes;
			return parsed;
		}
	}
	if (mime->hasText())
	{
		const QByteArray bytes = mime->text().toUtf8();
		if (auto parsed = Core::parseClipboardJson(bytes))
		{
			if (rawOut)
				*rawOut = bytes;
			return parsed;
		}
	}
	return std::nullopt;
}

void LogicGraphWindow::writeClipboardPayload(const Core::ClipboardPayload &payload)
{
	QClipboard *cb = QApplication::clipboard();
	if (!cb)
		return;
	const QByteArray bytes = Core::clipboardPayloadToBytes(payload);
	auto *mime = new QMimeData();
	mime->setData(QString::fromLatin1(Core::kClipboardMimeFormat), bytes);
	mime->setText(QString::fromUtf8(bytes));
	cb->setMimeData(mime);
}

void LogicGraphWindow::onCopySelected()
{
	if (!m_scene || !m_graphModel)
		return;

	std::vector<quint64> nodeIds;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo)
			nodeIds.push_back(static_cast<quint64>(ngo->nodeId()));
	}
	const std::vector<quint64> commentIds = m_scene->selectedCommentIds();

	const auto payload = Core::serializeClipboardSelection(m_graphModel->activeGraph(), nodeIds, commentIds);
	if (!payload)
		return;

	writeClipboardPayload(*payload);
	m_consecutivePasteCount = 0;
}

void LogicGraphWindow::onCutSelected()
{
	if (!m_scene || !m_graphModel)
		return;

	std::vector<quint64> nodeIds;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo)
			nodeIds.push_back(static_cast<quint64>(ngo->nodeId()));
	}
	const std::vector<quint64> commentIds = m_scene->selectedCommentIds();

	const auto payload = Core::serializeClipboardSelection(m_graphModel->activeGraph(), nodeIds, commentIds);
	if (!payload)
		return;

	writeClipboardPayload(*payload);
	m_consecutivePasteCount = 0;

	{
		Editor::ScopedUndoTransaction tx(m_graphModel.get(), QStringLiteral("Cut"));
		for (const Core::NodeInstance &ni : payload->nodes)
			m_graphModel->deleteNode(static_cast<QtNodes::NodeId>(ni.id));
		for (const Core::CommentBox &cb : payload->comments)
			m_graphModel->removeCommentBox(cb.id);
	}
	updateStatusBar();
}

void LogicGraphWindow::onPasteClipboard()
{
	if (!m_view)
		return;
	const QPoint cursorViewPos = m_view->mapFromGlobal(QCursor::pos());
	const QRect viewRect = m_view->viewport() ? m_view->viewport()->rect() : m_view->rect();
	const QPoint targetViewPos = viewRect.contains(cursorViewPos) ? cursorViewPos : viewRect.center();
	const QPointF anchor = m_view->mapToScene(targetViewPos);
	onPasteClipboardAt(anchor, false);
}

void LogicGraphWindow::onPasteClipboardAt(const QPointF &sceneAnchor, bool exactAnchor)
{
	if (!m_scene || !m_graphModel)
		return;

	QByteArray raw;
	const auto payload = readClipboardPayload(&raw);
	if (!payload)
		return;

	if (!exactAnchor && raw == m_lastPasteRaw && (sceneAnchor - m_lastPasteAnchor).manhattanLength() < 8.0)
		++m_consecutivePasteCount;
	else
		m_consecutivePasteCount = 0;

	m_lastPasteRaw = raw;
	m_lastPasteAnchor = sceneAnchor;

	const QPointF cascade = exactAnchor
		? QPointF()
		: QPointF(32.0 * static_cast<double>(m_consecutivePasteCount), 32.0 * static_cast<double>(m_consecutivePasteCount));
	const QPointF delta = (sceneAnchor + cascade) - Core::clipboardPayloadCenter(*payload);

	const Core::PasteResult res = m_graphModel->pasteClipboardPayload(*payload, delta, QStringLiteral("Paste"));
	if (res.createdNodeIds.empty() && res.createdCommentIds.empty())
		return;

	std::vector<QtNodes::NodeId> qtNodes;
	qtNodes.reserve(res.createdNodeIds.size());
	for (quint64 nid : res.createdNodeIds)
		qtNodes.push_back(static_cast<QtNodes::NodeId>(nid));

	m_scene->selectItems(qtNodes, res.createdCommentIds);
	if (m_detailsPanel)
	{
		if (qtNodes.size() == 1 && res.createdCommentIds.empty())
			m_detailsPanel->inspectNode(qtNodes.front());
		else if (qtNodes.empty() && res.createdCommentIds.size() == 1)
			m_detailsPanel->inspectCommentBox(res.createdCommentIds.front());
	}
	updateStatusBar();
}

void LogicGraphWindow::onDeleteSelected()
{
	if (!m_scene || !m_graphModel)
		return;

	std::vector<QtNodes::ConnectionId> connsToDelete;
	std::vector<QtNodes::NodeId> nodesToDelete;
	for (QGraphicsItem *item : m_scene->selectedItems())
	{
		if (auto *cgo = qgraphicsitem_cast<QtNodes::ConnectionGraphicsObject *>(item))
		{
			if (cgo->connectionState().requiredPort() == QtNodes::PortType::None)
				connsToDelete.push_back(cgo->connectionId());
		}
		else if (auto *ngo = qgraphicsitem_cast<QtNodes::NodeGraphicsObject *>(item))
		{
			const Core::NodeInstance *ni = m_graphModel->activeGraph().findNode(static_cast<quint64>(ngo->nodeId()));
			if (ni && ni->descriptorId != QStringLiteral("core.func.entry"))
				nodesToDelete.push_back(ngo->nodeId());
		}
	}
	const std::vector<quint64> commentsToDelete = m_scene->selectedCommentIds();

	if (connsToDelete.empty() && nodesToDelete.empty() && commentsToDelete.empty())
		return;

	{
		Editor::ScopedUndoTransaction tx(m_graphModel.get(), QStringLiteral("Delete Selection"));
		for (const QtNodes::ConnectionId &cid : connsToDelete)
		{
			if (m_graphModel->connectionExists(cid))
				m_graphModel->deleteConnection(cid);
		}
		for (QtNodes::NodeId nid : nodesToDelete)
			m_graphModel->deleteNode(nid);
		for (quint64 cid : commentsToDelete)
			m_graphModel->removeCommentBox(cid);
	}
	updateStatusBar();
}

void LogicGraphWindow::onSelectionContextMenu(const QPointF &scenePos, const QPoint &globalPos)
{
	if (!m_scene || !m_graphModel)
		return;

	bool hasCopyable = !m_scene->selectedCommentIds().empty();
	bool hasAnyNode = !m_scene->selectedNodes().empty();
	if (!hasCopyable)
	{
		for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
		{
			if (!ngo)
				continue;
			const Core::NodeInstance *ni = m_graphModel->activeGraph().findNode(static_cast<quint64>(ngo->nodeId()));
			if (ni && ni->descriptorId != QStringLiteral("core.func.entry"))
			{
				hasCopyable = true;
				break;
			}
		}
	}

	bool hasCompleteWire = false;
	for (QGraphicsItem *item : m_scene->selectedItems())
	{
		if (auto *cgo = qgraphicsitem_cast<QtNodes::ConnectionGraphicsObject *>(item))
		{
			if (cgo->connectionState().requiredPort() == QtNodes::PortType::None)
			{
				hasCompleteWire = true;
				break;
			}
		}
	}

	QMenu menu(this);
	if (m_scene->selectedNodes().size() == 1)
	{
		if (QtNodes::NodeGraphicsObject *ngo = m_scene->selectedNodes().front())
		{
			const Core::NodeInstance *ni = m_graphModel->activeGraph().findNode(static_cast<quint64>(ngo->nodeId()));
			if (ni)
			{
				if ((ni->descriptorId == QStringLiteral("core.var.get") ||
					 ni->descriptorId == QStringLiteral("core.var.set")))
				{
					const QString varRef = ni->properties.value(QStringLiteral("variableId")).toString();
					if (const Core::VariableDecl *v = m_graphModel->document().findVariable(varRef))
					{
						menu.addAction(QStringLiteral("Find References to '%1'").arg(v->name), this, [this, id = v->id]() {
							onFindVariableReferences(id);
						});
						menu.addSeparator();
					}
				}
				else if (ni->descriptorId == QStringLiteral("core.func.call"))
				{
					const QString graphRef = ni->properties.value(QStringLiteral("graphId")).toString();
					if (const Core::FunctionGraph *fg = m_graphModel->document().findGraph(graphRef); fg && !fg->isEventGraph)
					{
						menu.addAction(QStringLiteral("Find References to '%1'").arg(fg->name), this, [this, id = fg->id]() {
							onFindFunctionReferences(id);
						});
						menu.addSeparator();
					}
				}
				else if (ni->descriptorId == QStringLiteral("core.event.call_dispatcher") ||
					ni->descriptorId == QStringLiteral("core.event.bind_dispatcher"))
				{
					const QString dispRef = ni->properties.value(QStringLiteral("dispatcherId")).toString();
					if (const Core::EventDispatcherDecl *disp = m_graphModel->document().findEventDispatcher(dispRef))
					{
						menu.addAction(QStringLiteral("Find References to '%1'").arg(disp->name), this, [this, id = disp->id]() {
							onFindEventDispatcherReferences(id);
						});
						menu.addSeparator();
					}
				}
			}
		}
	}

	QAction *copyAct = menu.addAction(QStringLiteral("Copy (Ctrl+C)"), this, &LogicGraphWindow::onCopySelected);
	copyAct->setEnabled(hasCopyable);
	QAction *cutAct = menu.addAction(QStringLiteral("Cut (Ctrl+X)"), this, &LogicGraphWindow::onCutSelected);
	cutAct->setEnabled(hasCopyable);
	QAction *dupAct = menu.addAction(QStringLiteral("Duplicate (Ctrl+D)"), this, &LogicGraphWindow::onDuplicateSelectedNodes);
	dupAct->setEnabled(hasCopyable);
	QAction *pasteAct = menu.addAction(QStringLiteral("Paste (Ctrl+V)"), this, [this, scenePos]() {
		onPasteClipboardAt(scenePos, true);
	});
	pasteAct->setEnabled(hasValidClipboardPayload());
	menu.addSeparator();
	if (canToggleBreakpointOnSelection())
		menu.addAction(QStringLiteral("Toggle Breakpoint (F9)"), this, &LogicGraphWindow::onToggleBreakpointSelected);
	if (canCollapseCurrentSelection())
		menu.addAction(QStringLiteral("Collapse to Function..."), this, &LogicGraphWindow::onCollapseSelectionToFunction);
	if (m_scene->selectedNodes().size() >= 2)
	{
		QMenu *alignMenu = menu.addMenu(QStringLiteral("Align"));
		alignMenu->addAction(QStringLiteral("Align Left"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Left); });
		alignMenu->addAction(QStringLiteral("Align Right"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Right); });
		alignMenu->addAction(QStringLiteral("Align Top"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Top); });
		alignMenu->addAction(QStringLiteral("Align Bottom"), this, [this]() { onAlignSelectedNodes(NodeAlignMode::Bottom); });
		alignMenu->addSeparator();
		const bool canDistribute = (m_scene->selectedNodes().size() >= 3);
		QAction *distHorizAct = alignMenu->addAction(QStringLiteral("Distribute Horizontally"), this, [this]() { onDistributeSelectedNodes(true); });
		distHorizAct->setEnabled(canDistribute);
		QAction *distVertAct = alignMenu->addAction(QStringLiteral("Distribute Vertically"), this, [this]() { onDistributeSelectedNodes(false); });
		distVertAct->setEnabled(canDistribute);
	}
	if (hasAnyNode)
		menu.addAction(QStringLiteral("Add Comment Around Selection (C)"), this, &LogicGraphWindow::onAddCommentBox);
	QAction *delAct = menu.addAction(QStringLiteral("Delete (Del)"), this, &LogicGraphWindow::onDeleteSelected);
	delAct->setEnabled(hasCopyable || hasCompleteWire);
	menu.exec(globalPos);
}

bool LogicGraphWindow::canCollapseCurrentSelection() const
{
	if (!m_scene || !m_graphModel)
		return false;

	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (!ngo)
			continue;
		const Core::NodeInstance *ni = m_graphModel->activeGraph().findNode(static_cast<quint64>(ngo->nodeId()));
		if (!ni)
			continue;
		const Core::NodeDescriptor *desc = m_graphModel->catalog().findNode(ni->descriptorId);
		if (!desc || desc->isEntryPoint)
			continue;
		if (ni->descriptorId == QStringLiteral("core.func.entry") ||
			ni->descriptorId == QStringLiteral("core.func.return") ||
			ni->descriptorId == QStringLiteral("core.flow.return"))
		{
			continue;
		}
		return true;
	}
	return false;
}

void LogicGraphWindow::onCollapseSelectionToFunction()
{
	if (!m_scene || !m_graphModel)
		return;

	std::vector<quint64> nodeIds;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo)
			nodeIds.push_back(static_cast<quint64>(ngo->nodeId()));
	}
	const std::vector<quint64> commentIds = m_scene->selectedCommentIds();

	if (nodeIds.empty())
	{
		QMessageBox::information(this, QStringLiteral("Collapse to Function"), QStringLiteral("Select at least one node to collapse."));
		return;
	}

	bool ok = false;
	const QString chosenName = QInputDialog::getText(
		this,
		QStringLiteral("Collapse to Function"),
		QStringLiteral("Function name:"),
		QLineEdit::Normal,
		QStringLiteral("NewCollapsedFunction"),
		&ok);
	if (!ok)
		return;

	const Core::CollapseResult res = m_graphModel->collapseSelectionToFunction(nodeIds, commentIds, chosenName);
	if (!res.ok)
	{
		QMessageBox::warning(this, QStringLiteral("Collapse to Function"), res.error);
		return;
	}

	const QtNodes::NodeId qtCallId = static_cast<QtNodes::NodeId>(res.callNodeId);
	m_scene->selectItems({qtCallId}, {});
	if (m_detailsPanel)
		m_detailsPanel->inspectNode(qtCallId);
	updateStatusBar();

	if (m_compileOutput)
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Refactor] Collapsed selection into %1 function '%2' (%3 in, %4 out).")
				.arg(res.isPure ? QStringLiteral("pure") : QStringLiteral("impure"))
				.arg(res.newGraphName)
				.arg(res.inputCount)
				.arg(res.outputCount));
	}
}

void LogicGraphWindow::onAlignSelectedNodes(NodeAlignMode mode)
{
	if (!m_scene || !m_graphModel)
		return;

	struct NodeGeom
	{
		QtNodes::NodeId id = QtNodes::InvalidNodeId;
		QPointF pos;
		QRectF rect;
	};
	std::vector<NodeGeom> items;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo)
			items.push_back(NodeGeom{ngo->nodeId(), ngo->pos(), ngo->sceneBoundingRect()});
	}
	if (items.size() < 2)
		return;

	double targetEdge = 0.0;
	QString label;
	switch (mode)
	{
	case NodeAlignMode::Left:
		targetEdge = items.front().rect.left();
		for (const auto &it : items)
			targetEdge = std::min(targetEdge, it.rect.left());
		label = QStringLiteral("Align Nodes Left");
		break;
	case NodeAlignMode::Right:
		targetEdge = items.front().rect.right();
		for (const auto &it : items)
			targetEdge = std::max(targetEdge, it.rect.right());
		label = QStringLiteral("Align Nodes Right");
		break;
	case NodeAlignMode::Top:
		targetEdge = items.front().rect.top();
		for (const auto &it : items)
			targetEdge = std::min(targetEdge, it.rect.top());
		label = QStringLiteral("Align Nodes Top");
		break;
	case NodeAlignMode::Bottom:
		targetEdge = items.front().rect.bottom();
		for (const auto &it : items)
			targetEdge = std::max(targetEdge, it.rect.bottom());
		label = QStringLiteral("Align Nodes Bottom");
		break;
	}

	Editor::ScopedUndoTransaction tx(m_graphModel.get(), label);
	for (const auto &it : items)
	{
		QPointF newPos = it.pos;
		switch (mode)
		{
		case NodeAlignMode::Left:
			newPos.rx() += (targetEdge - it.rect.left());
			break;
		case NodeAlignMode::Right:
			newPos.rx() += (targetEdge - it.rect.right());
			break;
		case NodeAlignMode::Top:
			newPos.ry() += (targetEdge - it.rect.top());
			break;
		case NodeAlignMode::Bottom:
			newPos.ry() += (targetEdge - it.rect.bottom());
			break;
		}
		m_graphModel->setNodeData(it.id, QtNodes::NodeRole::Position, newPos);
	}
}

void LogicGraphWindow::onDistributeSelectedNodes(bool horizontal)
{
	if (!m_scene || !m_graphModel)
		return;

	struct NodeGeom
	{
		QtNodes::NodeId id = QtNodes::InvalidNodeId;
		QPointF pos;
		QRectF rect;
	};
	std::vector<NodeGeom> items;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo)
			items.push_back(NodeGeom{ngo->nodeId(), ngo->pos(), ngo->sceneBoundingRect()});
	}
	if (items.size() < 3)
		return;

	std::sort(items.begin(), items.end(), [horizontal](const NodeGeom &a, const NodeGeom &b) {
		const double ca = horizontal ? a.rect.center().x() : a.rect.center().y();
		const double cb = horizontal ? b.rect.center().x() : b.rect.center().y();
		if (ca != cb)
			return ca < cb;
		return a.id < b.id;
	});

	const double startEdge = horizontal ? items.front().rect.left() : items.front().rect.top();
	const double endEdge = horizontal ? items.back().rect.right() : items.back().rect.bottom();
	double totalExtent = 0.0;
	for (const auto &it : items)
		totalExtent += (horizontal ? it.rect.width() : it.rect.height());

	const double gap = (endEdge - startEdge - totalExtent) / static_cast<double>(items.size() - 1);
	Editor::ScopedUndoTransaction tx(
		m_graphModel.get(),
		horizontal ? QStringLiteral("Distribute Horizontally") : QStringLiteral("Distribute Vertically"));

	if (gap >= 0.0)
	{
		double cursor = startEdge + (horizontal ? items.front().rect.width() : items.front().rect.height()) + gap;
		for (size_t i = 1; i + 1 < items.size(); ++i)
		{
			const NodeGeom &it = items[i];
			QPointF newPos = it.pos;
			if (horizontal)
				newPos.rx() += (cursor - it.rect.left());
			else
				newPos.ry() += (cursor - it.rect.top());
			m_graphModel->setNodeData(it.id, QtNodes::NodeRole::Position, newPos);
			cursor += (horizontal ? it.rect.width() : it.rect.height()) + gap;
		}
	}
	else
	{
		const double firstCenter = horizontal ? items.front().rect.center().x() : items.front().rect.center().y();
		const double lastCenter = horizontal ? items.back().rect.center().x() : items.back().rect.center().y();
		const double step = (lastCenter - firstCenter) / static_cast<double>(items.size() - 1);
		for (size_t i = 1; i + 1 < items.size(); ++i)
		{
			const NodeGeom &it = items[i];
			const double desiredCenter = firstCenter + step * static_cast<double>(i);
			const double curCenter = horizontal ? it.rect.center().x() : it.rect.center().y();
			QPointF newPos = it.pos;
			if (horizontal)
				newPos.rx() += (desiredCenter - curCenter);
			else
				newPos.ry() += (desiredCenter - curCenter);
			m_graphModel->setNodeData(it.id, QtNodes::NodeRole::Position, newPos);
		}
	}
}

void LogicGraphWindow::onDuplicateSelectedNodes()
{
	if (!m_scene || !m_graphModel)
		return;

	std::vector<quint64> nodeIds;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo)
			nodeIds.push_back(static_cast<quint64>(ngo->nodeId()));
	}
	const std::vector<quint64> commentIds = m_scene->selectedCommentIds();

	const auto payload = Core::serializeClipboardSelection(m_graphModel->activeGraph(), nodeIds, commentIds);
	if (!payload)
		return;

	const Core::PasteResult res = m_graphModel->pasteClipboardPayload(
		*payload,
		QPointF(40.0, 40.0),
		QStringLiteral("Duplicate"));
	if (res.createdNodeIds.empty() && res.createdCommentIds.empty())
		return;

	std::vector<QtNodes::NodeId> qtNodes;
	qtNodes.reserve(res.createdNodeIds.size());
	for (quint64 nid : res.createdNodeIds)
		qtNodes.push_back(static_cast<QtNodes::NodeId>(nid));

	m_scene->selectItems(qtNodes, res.createdCommentIds);
	if (m_detailsPanel)
	{
		if (qtNodes.size() == 1 && res.createdCommentIds.empty())
			m_detailsPanel->inspectNode(qtNodes.front());
		else if (qtNodes.empty() && res.createdCommentIds.size() == 1)
			m_detailsPanel->inspectCommentBox(res.createdCommentIds.front());
	}
	updateStatusBar();
}

void LogicGraphWindow::onFrameSelectionOrFit()
{
	if (!m_scene || !m_view)
		return;
	const auto selected = m_scene->selectedNodes();
	if (selected.empty())
	{
		onFitView();
		return;
	}
	QRectF bounds;
	for (QtNodes::NodeGraphicsObject *ngo : selected)
	{
		if (ngo)
			bounds |= ngo->sceneBoundingRect();
	}
	if (!bounds.isEmpty())
		m_view->fitInView(bounds.adjusted(-80, -80, 80, 80), Qt::KeepAspectRatio);
}

void LogicGraphWindow::onDiagnosticActivated(const QString &graphId, QtNodes::NodeId nodeId)
{
	if (!m_scene || !m_view || !m_graphModel)
		return;
	if (!graphId.isEmpty() && graphId != m_graphModel->activeGraphId())
	{
		m_scene->clearSelection();
		if (m_graphModel->setActiveGraph(graphId))
			updateStatusBar();
	}
	if (nodeId == QtNodes::InvalidNodeId || !m_graphModel->nodeExists(nodeId))
		return;
	m_scene->clearSelection();
	if (auto *ngo = m_scene->nodeGraphicsObject(nodeId))
	{
		ngo->setSelected(true);
		m_view->centerOn(ngo);
	}
	m_detailsPanel->inspectNode(nodeId);
}

void LogicGraphWindow::onOpenFindInBlueprint()
{
	setSearchPanelVisible(true);
	if (m_searchPanel)
		m_searchPanel->focusSearchInput();
}

void LogicGraphWindow::onFindVariableReferences(const QString &variableId)
{
	if (variableId.isEmpty())
		return;
	setSearchPanelVisible(true);
	if (m_searchPanel)
		m_searchPanel->showVariableReferences(variableId);
}

void LogicGraphWindow::onFindFunctionReferences(const QString &graphId)
{
	if (graphId.isEmpty())
		return;
	setSearchPanelVisible(true);
	if (m_searchPanel)
		m_searchPanel->showFunctionReferences(graphId);
}

void LogicGraphWindow::onFindEventDispatcherReferences(const QString &dispatcherId)
{
	if (dispatcherId.isEmpty())
		return;
	setSearchPanelVisible(true);
	if (m_searchPanel)
		m_searchPanel->showEventDispatcherReferences(dispatcherId);
}

void LogicGraphWindow::onSearchMatchActivated(
	const QString &graphId,
	Core::SearchTargetKind kind,
	quint64 targetId)
{
	if (!m_scene || !m_view || !m_graphModel)
		return;
	if (!graphId.isEmpty() && graphId != m_graphModel->activeGraphId())
	{
		m_scene->clearSelection();
		if (!m_graphModel->setActiveGraph(graphId))
			return;
		updateStatusBar();
	}

	if (kind == Core::SearchTargetKind::Comment)
	{
		m_scene->selectCommentBox(targetId);
		if (auto *item = m_scene->commentGraphicsItem(targetId))
			m_view->centerOn(item);
		if (m_detailsPanel)
			m_detailsPanel->inspectCommentBox(targetId);
		return;
	}

	const QtNodes::NodeId qid = static_cast<QtNodes::NodeId>(targetId);
	if (qid == QtNodes::InvalidNodeId || !m_graphModel->nodeExists(qid))
		return;
	m_scene->clearSelection();
	if (auto *ngo = m_scene->nodeGraphicsObject(qid))
	{
		ngo->setSelected(true);
		m_view->centerOn(ngo);
	}
	if (m_detailsPanel)
		m_detailsPanel->inspectNode(qid);
}

bool LogicGraphWindow::confirmDiscardChanges()
{
	if (!m_dirty || !m_graphModel)
		return true;

	const QMessageBox::StandardButton choice = QMessageBox::question(
		this,
		QStringLiteral("Unsaved Blueprint Changes"),
		QStringLiteral("Blueprint '%1' has unsaved changes. Save before continuing?")
			.arg(m_graphModel->document().className),
		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
		QMessageBox::Save);

	if (choice == QMessageBox::Cancel)
		return false;
	if (choice == QMessageBox::Save)
	{
		onSaveGraph();
		return !m_dirty;
	}
	return true;
}

void LogicGraphWindow::markDirty(bool dirty)
{
	if (m_dirty == dirty)
		return;
	m_dirty = dirty;
	updateWindowTitle();
	updateStatusBar();
}

void LogicGraphWindow::updateWindowTitle()
{
	if (!m_graphModel)
		return;

	const QString name = m_currentFilePath.isEmpty()
		? m_graphModel->document().className
		: QFileInfo(m_currentFilePath).fileName();
	setWindowTitle(QStringLiteral("Logic Graph - %1%2").arg(name, m_dirty ? QStringLiteral("*") : QString()));
}

void LogicGraphWindow::updateSceneSelectionActions()
{
	if (m_attachAction)
	{
		const QStringList names = Editor::UnigineBridge::selectedSceneNodeNames();
		if (names.isEmpty())
		{
			m_attachAction->setText(QStringLiteral("Attach to Selected"));
			m_attachAction->setToolTip(QStringLiteral("Select node(s) in World Hierarchy or Viewport, then attach this Blueprint component"));
		}
		else if (names.size() == 1)
		{
			QString shortName = names.first();
			if (shortName.size() > 18)
				shortName = shortName.left(15) + QStringLiteral("...");
			m_attachAction->setText(QStringLiteral("Attach to '%1'").arg(shortName));
			m_attachAction->setToolTip(QStringLiteral("Attach component to selected node '%1'").arg(names.first()));
		}
		else
		{
			m_attachAction->setText(QStringLiteral("Attach (%1 nodes)").arg(names.size()));
			m_attachAction->setToolTip(QStringLiteral("Attach component to %1 selected nodes").arg(names.size()));
		}
	}

	if (m_openSelectedAssetAction)
	{
		const QString bpPath = Editor::UnigineBridge::selectedBlueprintAssetPathFromEditor();
		if (bpPath.isEmpty())
		{
			m_openSelectedAssetAction->setVisible(false);
		}
		else
		{
			m_openSelectedAssetAction->setText(QStringLiteral("Open '%1'").arg(QFileInfo(bpPath).fileName()));
			m_openSelectedAssetAction->setToolTip(bpPath);
			m_openSelectedAssetAction->setVisible(true);
		}
	}
}

void LogicGraphWindow::setSearchPanelVisible(bool visible)
{
	if (m_searchPanel)
	{
		m_searchPanel->setVisible(visible);
		if (visible && m_centerSplitter)
		{
			QList<int> sizes = m_centerSplitter->sizes();
			if (sizes.size() >= 3 && sizes[1] <= 0)
			{
				const int take = 160;
				sizes[0] = std::max(160, sizes[0] - take);
				sizes[1] = take;
				m_centerSplitter->setSizes(sizes);
			}
		}
	}
	if (m_searchViewAction)
	{
		const bool prev = m_searchViewAction->blockSignals(true);
		m_searchViewAction->setChecked(visible);
		m_searchViewAction->blockSignals(prev);
	}
	if (m_findToggleBtn)
	{
		const bool prev = m_findToggleBtn->blockSignals(true);
		m_findToggleBtn->setChecked(visible);
		m_findToggleBtn->blockSignals(prev);
	}
}

void LogicGraphWindow::setOutputLogVisible(bool visible)
{
	if (m_compileOutput)
	{
		m_compileOutput->setVisible(visible);
		if (visible && m_centerSplitter)
		{
			QList<int> sizes = m_centerSplitter->sizes();
			if (sizes.size() >= 3 && sizes[2] <= 0)
			{
				const int take = 120;
				sizes[0] = std::max(160, sizes[0] - take);
				sizes[2] = take;
				m_centerSplitter->setSizes(sizes);
			}
		}
	}
	if (m_outputLogViewAction)
	{
		const bool prev = m_outputLogViewAction->blockSignals(true);
		m_outputLogViewAction->setChecked(visible);
		m_outputLogViewAction->blockSignals(prev);
	}
	if (m_logToggleBtn)
	{
		const bool prev = m_logToggleBtn->blockSignals(true);
		m_logToggleBtn->setChecked(visible);
		m_logToggleBtn->blockSignals(prev);
	}
}

void LogicGraphWindow::updateLogToggleText()
{
	if (!m_logToggleBtn || !m_compileOutput)
		return;
	const int errs = m_compileOutput->errorCount();
	m_logToggleBtn->setText(errs > 0 ? QStringLiteral("Log (%1 err)").arg(errs) : QStringLiteral("Log"));
}

void LogicGraphWindow::clearPendingAttach()
{
	m_pendingAttachClassName.clear();
	m_pendingAttachCsVirtualPath.clear();
	m_pendingAttachNodeIds.clear();
	if (m_pendingAttachTimeout)
		m_pendingAttachTimeout->stop();
}

void LogicGraphWindow::tryCompletePendingAttach()
{
	if (m_pendingAttachClassName.isEmpty() || !m_graphModel)
		return;

	const Unigine::PropertyPtr prop = Editor::UnigineBridge::findCompiledComponentProperty(
		m_pendingAttachClassName,
		m_pendingAttachCsVirtualPath,
		QString());
	if (!prop)
		return;

	const QString propGuid = QString::fromUtf8(prop->getGUID().makeString().get());
	if (!propGuid.isEmpty() &&
		m_graphModel->document().className == m_pendingAttachClassName &&
		m_graphModel->document().propertyGuid != propGuid)
	{
		m_suppressDirtyTracking = true;
		m_graphModel->setPropertyGuid(propGuid);
		m_suppressDirtyTracking = false;
	}

	const auto res = Editor::UnigineBridge::attachPropertyToNodes(prop, m_pendingAttachNodeIds);
	if (m_compileOutput)
	{
		if (!res.ok)
		{
			m_compileOutput->appendStatusMessage(QStringLiteral("[Scene] Deferred attach failed: %1").arg(res.error), true);
		}
		else if (res.attachedCount > 0)
		{
			m_compileOutput->appendStatusMessage(
				QStringLiteral("[Scene] Component ready — attached '%1' to %2 node(s): %3")
					.arg(m_pendingAttachClassName)
					.arg(res.attachedCount)
					.arg(res.attachedNodeNames.join(QStringLiteral(", "))));
		}
		else
		{
			m_compileOutput->appendStatusMessage(
				QStringLiteral("[Scene] '%1' is already attached to selected node(s).").arg(m_pendingAttachClassName));
		}
	}

	clearPendingAttach();
}

bool LogicGraphWindow::saveToFile(const QString &filePath)
{
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		return false;

	const QJsonObject docJson = m_graphModel->document().toJson();
	file.write(QJsonDocument(docJson).toJson(QJsonDocument::Indented));
	file.close();

	m_currentFilePath = QFileInfo(filePath).absoluteFilePath();
	Editor::UnigineBridge::notifyAssetSaved(m_currentFilePath);
	if (m_palette)
		m_palette->refreshProjectBlueprints();
	m_forceDirtyUntilSave = false;
	m_suppressDirtyTracking = true;
	m_graphModel->setUndoClean();
	m_suppressDirtyTracking = false;
	markDirty(false);
	updateWindowTitle();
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

	const QJsonObject root = doc.object();
	std::optional<Core::BlueprintDocument> parsed;
	bool migratedFromV1 = false;
	QString migrationSummary;

	if (root.value(QStringLiteral("schemaVersion")).toInt(0) == 2)
	{
		QString parseErr;
		parsed = Core::BlueprintDocument::fromJson(root, &parseErr);
		if (!parsed)
		{
			QMessageBox::warning(this, QStringLiteral("Logic Graph"), parseErr);
			return false;
		}
	}
	else if (root.value(QStringLiteral("nodes")).isArray())
	{
		parsed = Core::BlueprintDocument::fromLegacyV1Json(
			root,
			m_graphModel->catalog(),
			sanitizeClassNameFromFile(filePath),
			&migrationSummary);
		if (!parsed)
		{
			QMessageBox::warning(this, QStringLiteral("Logic Graph"), QStringLiteral("Could not migrate legacy v1 graph:\n%1").arg(filePath));
			return false;
		}
		migratedFromV1 = true;
	}
	else
	{
		QMessageBox::warning(
			this,
			QStringLiteral("Unsupported Graph Format"),
			QStringLiteral("File '%1' is neither Blueprint v2 nor a recognized v1 graph.").arg(QFileInfo(filePath).fileName()));
		return false;
	}

	clearPendingAttach();
	m_suppressDirtyTracking = true;
	m_forceDirtyUntilSave = migratedFromV1;
	m_compileOutput->clear();
	updateLogToggleText();
	m_graphModel->loadDocument(std::move(*parsed));
	m_currentFilePath = QFileInfo(filePath).absoluteFilePath();
	m_lastCompiledCsVirtualPath.clear();
	m_suppressDirtyTracking = false;

	markDirty(m_forceDirtyUntilSave);
	updateWindowTitle();
	onFitView();
	updateStatusBar();
	if (m_detailsPanel)
		m_detailsPanel->refresh();

	if (migratedFromV1 && m_compileOutput)
	{
		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Migration] Auto-upgraded legacy v1 '%1' to Blueprint v2 (%2). Review and press Ctrl+S to save.")
				.arg(QFileInfo(filePath).fileName(), migrationSummary));
		setOutputLogVisible(true);
	}
	return true;
}

void LogicGraphWindow::updateStatusBar()
{
	if (!m_statusLabel || !m_graphModel)
		return;

	const size_t nodeCount = m_graphModel->allNodeIds().size();
	const QString baseText = m_currentFilePath.isEmpty()
		? m_graphModel->document().className
		: QFileInfo(m_currentFilePath).fileName();
	const QString fileText = m_dirty ? (baseText + QLatin1Char('*')) : baseText;

	m_statusLabel->setText(
		QStringLiteral("%1  ·  %2  ·  %3 nodes")
			.arg(fileText)
			.arg(m_graphModel->activeGraph().name)
			.arg(nodeCount));
	m_statusLabel->setToolTip(
		QStringLiteral("Catalog: %1 nodes\nShortcuts: F7 / Ctrl+B Compile | Ctrl+S Save | Ctrl+F Find | F9 Breakpoint | F5/F10 Continue/Step | Ctrl+Z/Y Undo/Redo | Ctrl+C/X/V Copy/Cut/Paste | Ctrl+D Duplicate | F Frame | C Comment")
			.arg(m_graphModel->catalog().allNodes().size()));
}

bool LogicGraphWindow::canToggleBreakpointOnSelection() const
{
	if (!m_scene || !m_graphModel)
		return false;
	for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
	{
		if (ngo && m_graphModel->canHaveBreakpoint(ngo->nodeId()))
			return true;
	}
	return false;
}

void LogicGraphWindow::onToggleBreakpointSelected()
{
	if (!m_scene || !m_graphModel)
		return;

	bool anyToggled = false;
	bool anyAdded = false;
	{
		Editor::ScopedUndoTransaction tx(m_graphModel.get(), QStringLiteral("Toggle Breakpoint"));
		for (QtNodes::NodeGraphicsObject *ngo : m_scene->selectedNodes())
		{
			if (!ngo)
				continue;
			const QtNodes::NodeId nid = ngo->nodeId();
			if (!m_graphModel->canHaveBreakpoint(nid))
				continue;
			const bool wasSet = m_graphModel->hasBreakpoint(nid);
			m_graphModel->toggleBreakpoint(nid);
			anyToggled = true;
			if (!wasSet && m_graphModel->hasBreakpoint(nid))
				anyAdded = true;
		}
	}

	if (!anyToggled)
		return;

	if (anyAdded && m_debugModeAction && !m_debugModeAction->isChecked())
		m_debugModeAction->setChecked(true);
	syncBreakpointsToDebugServer();
	if (m_scene)
		m_scene->update();
}

void LogicGraphWindow::onClearAllBreakpoints()
{
	if (!m_graphModel)
		return;
	m_graphModel->clearAllBreakpoints();
	syncBreakpointsToDebugServer();
	if (m_scene)
		m_scene->update();
}

void LogicGraphWindow::onDebugContinue()
{
	if (!m_debugServer || !m_graphModel)
		return;
	m_debugServer->continueInstance(m_graphModel->document().className, m_debugFilterInstanceId);
}

void LogicGraphWindow::onDebugStep()
{
	if (!m_debugServer || !m_graphModel)
		return;
	m_debugServer->stepInstance(m_graphModel->document().className, m_debugFilterInstanceId);
}

void LogicGraphWindow::syncBreakpointsToDebugServer()
{
	if (!m_debugServer || !m_graphModel)
		return;
	m_debugServer->setBreakpoints(m_graphModel->document().className, m_graphModel->allBreakpointKeys());
}

void LogicGraphWindow::refreshDebugUiState()
{
	if (!m_graphModel)
		return;

	const QString cls = m_graphModel->document().className;
	std::vector<Editor::DebugInstanceInfo> instances;
	std::optional<Editor::DebugInstanceInfo> paused;
	if (m_debugServer)
	{
		instances = m_debugServer->instancesForClass(cls);
		paused = m_debugServer->pausedInstanceForClass(cls, m_debugFilterInstanceId);
	}

	if (m_debugInstanceCombo && m_debugInstanceComboAction)
	{
		const qint64 prevFilter = m_debugFilterInstanceId;
		const bool prevBlock = m_debugInstanceCombo->blockSignals(true);
		m_debugInstanceCombo->clear();
		m_debugInstanceCombo->addItem(QStringLiteral("All Instances"), static_cast<qint64>(0));
		int restoreIdx = 0;
		for (const Editor::DebugInstanceInfo &inst : instances)
		{
			const QString itemLabel = QStringLiteral("%1#%2%3")
				.arg(inst.nodeName.isEmpty() ? QStringLiteral("Node") : inst.nodeName)
				.arg(inst.instanceId)
				.arg(inst.paused ? QStringLiteral(" [Paused]") : QString());
			m_debugInstanceCombo->addItem(itemLabel, inst.instanceId);
			if (inst.instanceId == prevFilter)
				restoreIdx = m_debugInstanceCombo->count() - 1;
		}
		m_debugInstanceCombo->setCurrentIndex(restoreIdx);
		m_debugFilterInstanceId = m_debugInstanceCombo->itemData(restoreIdx).toLongLong();
		m_debugInstanceCombo->blockSignals(prevBlock);
		m_debugInstanceComboAction->setVisible(!instances.empty());
	}

	if (m_debugFilterInstanceId != 0 && m_debugServer)
		paused = m_debugServer->pausedInstanceForClass(cls, m_debugFilterInstanceId);

	const bool isPaused = paused.has_value();
	if (m_debugContinueAction)
		m_debugContinueAction->setVisible(isPaused);
	if (m_debugStepAction)
		m_debugStepAction->setVisible(isPaused);
	if (m_debugContinueShortcut)
		m_debugContinueShortcut->setEnabled(isPaused);
	if (m_debugStepShortcut)
		m_debugStepShortcut->setEnabled(isPaused);

	if (m_debugStatusBtn)
	{
		if (isPaused)
		{
			m_debugStatusBtn->setText(QStringLiteral("PAUSED"));
			m_debugStatusBtn->setStyleSheet(QStringLiteral("color: #F2B834; font-weight: 600;"));
			m_debugStatusBtn->setVisible(true);
		}
		else if (!instances.empty())
		{
			m_debugStatusBtn->setText(QStringLiteral("Live (%1)").arg(instances.size()));
			m_debugStatusBtn->setStyleSheet(QStringLiteral("color: #93D73B; font-weight: 600;"));
			m_debugStatusBtn->setVisible(true);
		}
		else
		{
			m_debugStatusBtn->setVisible(false);
		}
	}

	if (!isPaused && m_graphModel)
	{
		m_graphModel->setPausedNode(QString(), 0);
		if (m_scene)
			m_scene->update();
	}
}

void LogicGraphWindow::onDebugExecutionTraced(
	const QString &className,
	qint64 instanceId,
	const QString &graphId,
	quint64 fromNodeId,
	const QString &fromPinId,
	quint64 toNodeId,
	const QString &toPinId)
{
	if (!m_graphModel || className != m_graphModel->document().className)
		return;
	if (m_debugFilterInstanceId != 0 && m_debugFilterInstanceId != instanceId)
		return;

	m_graphModel->recordExecutionTrace(graphId, fromNodeId, fromPinId, toNodeId, toPinId);
	if (m_scene)
		m_scene->update();
	if (m_debugRepaintTimer && !m_debugRepaintTimer->isActive())
		m_debugRepaintTimer->start();
}

void LogicGraphWindow::onDebugExecutionPaused(const Editor::DebugInstanceInfo &info)
{
	if (!m_graphModel || info.className != m_graphModel->document().className)
		return;
	if (m_debugFilterInstanceId != 0 && m_debugFilterInstanceId != info.instanceId)
		return;

	m_graphModel->setPausedNode(info.pausedGraphId, info.pausedNodeId);
	if (!info.pausedGraphId.isEmpty() && info.pausedNodeId != 0)
		onSearchMatchActivated(info.pausedGraphId, Core::SearchTargetKind::Node, info.pausedNodeId);
	refreshDebugUiState();
	if (m_scene)
		m_scene->update();

	if (m_compileOutput)
	{
		QString nodeTitle = QStringLiteral("Node #%1").arg(info.pausedNodeId);
		if (const Core::FunctionGraph *fg = m_graphModel->document().findGraph(info.pausedGraphId))
		{
			if (const Core::NodeInstance *ni = fg->findNode(info.pausedNodeId))
				nodeTitle = Core::resolveNodeDisplayTitle(m_graphModel->document(), *fg, *ni, m_graphModel->types(), m_graphModel->catalog());
		}

		QStringList varKeys = info.pausedVars.keys();
		varKeys.sort(Qt::CaseInsensitive);
		QStringList varParts;
		varParts.reserve(varKeys.size());
		for (const QString &k : varKeys)
			varParts << QStringLiteral("%1 = %2").arg(k, info.pausedVars.value(k));

		const QString varsSummary = varParts.isEmpty()
			? QStringLiteral("(no blueprint variables)")
			: varParts.join(QStringLiteral(", "));

		m_compileOutput->appendStatusMessage(
			QStringLiteral("[Debug] Paused at '%1' (#%2) [%3#%4] — %5")
				.arg(nodeTitle)
				.arg(info.pausedNodeId)
				.arg(info.nodeName.isEmpty() ? QStringLiteral("Node") : info.nodeName)
				.arg(info.instanceId)
				.arg(varsSummary));
		updateLogToggleText();
		setOutputLogVisible(true);
	}
}

void LogicGraphWindow::onDebugExecutionResumed(const QString &className, qint64 instanceId)
{
	if (!m_graphModel || className != m_graphModel->document().className)
		return;
	if (m_debugFilterInstanceId != 0 && m_debugFilterInstanceId != instanceId)
		return;

	m_graphModel->setPausedNode(QString(), 0);
	refreshDebugUiState();
	if (m_scene)
		m_scene->update();
}

void LogicGraphWindow::updateZoomLabel(double scale)
{
	if (!m_zoomLabel)
		return;
	const int pct = static_cast<int>(std::round(scale * 100.0));
	m_zoomLabel->setText(QStringLiteral("%1%").arg(pct));
}

} // namespace LogicGraph
