#include "MyBlueprintPanel.h"
#include "BlueprintGraphModel.h"
#include "../LogicGraphView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace LogicGraph::Editor
{

namespace
{

constexpr int kRoleVarId = Qt::UserRole + 1;
constexpr int kRoleGraphId = Qt::UserRole + 2;
constexpr int kRoleIsEventGraph = Qt::UserRole + 3;
constexpr int kRoleDispatcherId = Qt::UserRole + 4;

QIcon makeTypeDot(const QColor &c)
{
	QPixmap pm(10, 10);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(c);
	p.drawEllipse(1, 1, 8, 8);
	return QIcon(pm);
}

} // namespace

DraggableVariableList::DraggableVariableList(QWidget *parent)
	: QListWidget(parent)
{
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
}

QStringList DraggableVariableList::mimeTypes() const
{
	return {QString::fromLatin1(kVariableMimeFormat)};
}

QMimeData *DraggableVariableList::mimeData(const QList<QListWidgetItem *> &items) const
{
	if (items.isEmpty())
		return nullptr;
	const QString varId = items.first()->data(kRoleVarId).toString();
	if (varId.isEmpty())
		return nullptr;
	auto *mime = new QMimeData();
	mime->setData(QString::fromLatin1(kVariableMimeFormat), varId.toUtf8());
	return mime;
}

DraggableFunctionList::DraggableFunctionList(QWidget *parent)
	: QListWidget(parent)
{
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
}

QStringList DraggableFunctionList::mimeTypes() const
{
	return {QString::fromLatin1(kFunctionMimeFormat)};
}

QMimeData *DraggableFunctionList::mimeData(const QList<QListWidgetItem *> &items) const
{
	if (items.isEmpty())
		return nullptr;
	if (items.first()->data(kRoleIsEventGraph).toBool())
		return nullptr;
	const QString graphId = items.first()->data(kRoleGraphId).toString();
	if (graphId.isEmpty())
		return nullptr;
	auto *mime = new QMimeData();
	mime->setData(QString::fromLatin1(kFunctionMimeFormat), graphId.toUtf8());
	return mime;
}

DraggableEventList::DraggableEventList(QWidget *parent)
	: QListWidget(parent)
{
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
}

QStringList DraggableEventList::mimeTypes() const
{
	return {QString::fromLatin1(kEventDispatcherMimeFormat)};
}

QMimeData *DraggableEventList::mimeData(const QList<QListWidgetItem *> &items) const
{
	if (items.isEmpty())
		return nullptr;
	const QString dispId = items.first()->data(kRoleDispatcherId).toString();
	if (dispId.isEmpty())
		return nullptr;
	auto *mime = new QMimeData();
	mime->setData(QString::fromLatin1(kEventDispatcherMimeFormat), dispId.toUtf8());
	return mime;
}

MyBlueprintPanel::MyBlueprintPanel(BlueprintGraphModel *model, QWidget *parent)
	: QWidget(parent)
	, m_model(model)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(6, 6, 6, 6);
	root->setSpacing(6);

	auto *split = new QSplitter(Qt::Vertical, this);
	split->setHandleWidth(1);

	// --- Functions section ---
	auto *funcContainer = new QWidget(split);
	auto *funcLayout = new QVBoxLayout(funcContainer);
	funcLayout->setContentsMargins(0, 0, 0, 4);
	funcLayout->setSpacing(4);

	auto *funcRow = new QHBoxLayout();
	funcRow->setContentsMargins(0, 0, 0, 0);
	funcRow->setSpacing(3);

	auto *funcTitle = new QLabel(QStringLiteral("Functions"), funcContainer);
	funcTitle->setProperty("lgRole", QStringLiteral("sectionHeader"));

	auto *classBtn = new QToolButton(funcContainer);
	classBtn->setText(QStringLiteral("Class"));
	classBtn->setToolTip(QStringLiteral("Edit Blueprint Class Settings"));
	classBtn->setAutoRaise(true);
	classBtn->setProperty("lgCompact", true);
	classBtn->setFixedHeight(20);

	auto *addFuncBtn = new QToolButton(funcContainer);
	addFuncBtn->setText(QStringLiteral("+"));
	addFuncBtn->setToolTip(QStringLiteral("Add Blueprint Function"));
	addFuncBtn->setAutoRaise(true);
	addFuncBtn->setProperty("lgIconBtn", true);
	addFuncBtn->setFixedSize(20, 20);

	auto *delFuncBtn = new QToolButton(funcContainer);
	delFuncBtn->setText(QStringLiteral("-"));
	delFuncBtn->setToolTip(QStringLiteral("Remove Selected Function"));
	delFuncBtn->setAutoRaise(true);
	delFuncBtn->setProperty("lgIconBtn", true);
	delFuncBtn->setFixedSize(20, 20);

	funcRow->addWidget(funcTitle, 1);
	funcRow->addWidget(classBtn);
	funcRow->addWidget(addFuncBtn);
	funcRow->addWidget(delFuncBtn);

	m_funcList = new DraggableFunctionList(funcContainer);
	m_funcList->setContextMenuPolicy(Qt::CustomContextMenu);
	funcLayout->addLayout(funcRow);
	funcLayout->addWidget(m_funcList, 1);

	// --- Event Dispatchers section ---
	auto *evContainer = new QWidget(split);
	auto *evLayout = new QVBoxLayout(evContainer);
	evLayout->setContentsMargins(0, 4, 0, 4);
	evLayout->setSpacing(4);

	auto *evRow = new QHBoxLayout();
	evRow->setContentsMargins(0, 0, 0, 0);
	evRow->setSpacing(3);

	auto *evTitle = new QLabel(QStringLiteral("Events"), evContainer);
	evTitle->setProperty("lgRole", QStringLiteral("sectionHeader"));

	auto *addEvBtn = new QToolButton(evContainer);
	addEvBtn->setText(QStringLiteral("+"));
	addEvBtn->setToolTip(QStringLiteral("Add Event Dispatcher"));
	addEvBtn->setAutoRaise(true);
	addEvBtn->setProperty("lgIconBtn", true);
	addEvBtn->setFixedSize(20, 20);

	auto *delEvBtn = new QToolButton(evContainer);
	delEvBtn->setText(QStringLiteral("-"));
	delEvBtn->setToolTip(QStringLiteral("Remove Selected Event Dispatcher"));
	delEvBtn->setAutoRaise(true);
	delEvBtn->setProperty("lgIconBtn", true);
	delEvBtn->setFixedSize(20, 20);

	evRow->addWidget(evTitle, 1);
	evRow->addWidget(addEvBtn);
	evRow->addWidget(delEvBtn);

	m_eventList = new DraggableEventList(evContainer);
	m_eventList->setContextMenuPolicy(Qt::CustomContextMenu);
	evLayout->addLayout(evRow);
	evLayout->addWidget(m_eventList, 1);

	// --- Variables section ---
	auto *varContainer = new QWidget(split);
	auto *varLayout = new QVBoxLayout(varContainer);
	varLayout->setContentsMargins(0, 4, 0, 0);
	varLayout->setSpacing(4);

	auto *topRow = new QHBoxLayout();
	topRow->setContentsMargins(0, 0, 0, 0);
	topRow->setSpacing(3);

	auto *title = new QLabel(QStringLiteral("Variables"), varContainer);
	title->setProperty("lgRole", QStringLiteral("sectionHeader"));

	auto *addBtn = new QToolButton(varContainer);
	addBtn->setText(QStringLiteral("+"));
	addBtn->setToolTip(QStringLiteral("Add Variable"));
	addBtn->setAutoRaise(true);
	addBtn->setProperty("lgIconBtn", true);
	addBtn->setFixedSize(20, 20);

	auto *delBtn = new QToolButton(varContainer);
	delBtn->setText(QStringLiteral("-"));
	delBtn->setToolTip(QStringLiteral("Remove Selected Variable"));
	delBtn->setAutoRaise(true);
	delBtn->setProperty("lgIconBtn", true);
	delBtn->setFixedSize(20, 20);

	topRow->addWidget(title, 1);
	topRow->addWidget(addBtn);
	topRow->addWidget(delBtn);

	m_list = new DraggableVariableList(varContainer);
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	varLayout->addLayout(topRow);
	varLayout->addWidget(m_list, 1);

	split->addWidget(funcContainer);
	split->addWidget(evContainer);
	split->addWidget(varContainer);
	split->setStretchFactor(0, 2);
	split->setStretchFactor(1, 2);
	split->setStretchFactor(2, 3);
	split->setSizes({160, 120, 220});

	root->addWidget(split, 1);

	connect(classBtn, &QToolButton::clicked, this, [this]() {
		m_funcList->clearSelection();
		m_eventList->clearSelection();
		m_list->clearSelection();
		Q_EMIT classSettingsRequested();
	});
	connect(addFuncBtn, &QToolButton::clicked, this, &MyBlueprintPanel::onAddFunction);
	connect(delFuncBtn, &QToolButton::clicked, this, &MyBlueprintPanel::onRemoveSelectedFunction);
	connect(m_funcList, &QListWidget::itemSelectionChanged, this, &MyBlueprintPanel::onFunctionSelectionChanged);
	connect(m_funcList, &QListWidget::itemDoubleClicked, this, &MyBlueprintPanel::onFunctionItemDoubleClicked);
	connect(m_funcList, &QWidget::customContextMenuRequested, this, &MyBlueprintPanel::onFunctionContextMenu);

	connect(addEvBtn, &QToolButton::clicked, this, &MyBlueprintPanel::onAddEventDispatcher);
	connect(delEvBtn, &QToolButton::clicked, this, &MyBlueprintPanel::onRemoveSelectedEventDispatcher);
	connect(m_eventList, &QListWidget::itemSelectionChanged, this, &MyBlueprintPanel::onEventSelectionChanged);
	connect(m_eventList, &QListWidget::itemDoubleClicked, this, &MyBlueprintPanel::onEventItemDoubleClicked);
	connect(m_eventList, &QWidget::customContextMenuRequested, this, &MyBlueprintPanel::onEventContextMenu);

	connect(addBtn, &QToolButton::clicked, this, &MyBlueprintPanel::onAddVariable);
	connect(delBtn, &QToolButton::clicked, this, &MyBlueprintPanel::onRemoveSelectedVariable);
	connect(m_list, &QListWidget::itemSelectionChanged, this, &MyBlueprintPanel::onSelectionChanged);
	connect(m_list, &QListWidget::itemDoubleClicked, this, &MyBlueprintPanel::onItemDoubleClicked);
	connect(m_list, &QWidget::customContextMenuRequested, this, &MyBlueprintPanel::onVariableContextMenu);

	if (m_model)
	{
		connect(m_model, &BlueprintGraphModel::variablesChanged, this, &MyBlueprintPanel::refresh);
		connect(m_model, &BlueprintGraphModel::eventDispatchersChanged, this, &MyBlueprintPanel::refresh);
		connect(m_model, &BlueprintGraphModel::graphsChanged, this, &MyBlueprintPanel::refresh);
		connect(m_model, &BlueprintGraphModel::activeGraphChanged, this, &MyBlueprintPanel::refresh);
	}

	refresh();
}

void MyBlueprintPanel::refresh()
{
	QString selectedFuncId;
	if (QListWidgetItem *curF = m_funcList->currentItem())
		selectedFuncId = curF->data(kRoleGraphId).toString();

	const bool funcBlocked = m_funcList->blockSignals(true);
	m_funcList->clear();
	if (m_model)
	{
		for (const Core::FunctionGraph &fg : m_model->document().graphs)
		{
			const QColor dotColor = fg.isEventGraph
				? QColor(184, 76, 76)
				: (fg.isPure ? QColor(75, 143, 122) : QColor(71, 128, 157));
			QString label = fg.name;
			if (!fg.isEventGraph && fg.isPure)
				label += QStringLiteral("  [Pure]");

			auto *item = new QListWidgetItem(makeTypeDot(dotColor), label, m_funcList);
			item->setData(kRoleGraphId, fg.id);
			item->setData(kRoleIsEventGraph, fg.isEventGraph);
			if (fg.isEventGraph)
			{
				item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
				item->setToolTip(QStringLiteral("Double-click to open EventGraph"));
			}
			else
			{
				item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
				item->setToolTip(QStringLiteral("Double-click tab to edit, or drag onto canvas to call '%1'").arg(fg.name));
			}

			if (fg.id == selectedFuncId)
				m_funcList->setCurrentItem(item);
		}
	}
	m_funcList->blockSignals(funcBlocked);

	QString selectedDispId;
	if (QListWidgetItem *curE = m_eventList->currentItem())
		selectedDispId = curE->data(kRoleDispatcherId).toString();

	const bool evBlocked = m_eventList->blockSignals(true);
	m_eventList->clear();
	if (m_model)
	{
		for (const Core::EventDispatcherDecl &d : m_model->document().eventDispatchers)
		{
			QString label = d.name;
			if (!d.params.empty())
				label += QStringLiteral("  (%1)").arg(d.params.size());
			auto *item = new QListWidgetItem(makeTypeDot(QColor(184, 76, 76)), label, m_eventList);
			item->setData(kRoleDispatcherId, d.id);
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
			item->setToolTip(QStringLiteral("Drag onto canvas or double-click to Call / Bind '%1'").arg(d.name));
			if (d.id == selectedDispId)
				m_eventList->setCurrentItem(item);
		}
	}
	m_eventList->blockSignals(evBlocked);

	QString selectedId;
	if (QListWidgetItem *cur = m_list->currentItem())
		selectedId = cur->data(kRoleVarId).toString();

	const bool blocked = m_list->blockSignals(true);
	m_list->clear();

	if (m_model)
	{
		for (const Core::VariableDecl &v : m_model->document().variables)
		{
			const QString typeName = m_model->types().displayNameForType(v.typeId);
			const QColor parsedDot(m_model->types().colorHexForType(v.typeId));
			const QColor dotColor = parsedDot.isValid() ? parsedDot : QColor(154, 164, 180);

			QString label = QStringLiteral("%1 : %2").arg(v.name, typeName);
			if (v.showInEditor)
				label += QStringLiteral("  [Editor]");

			auto *item = new QListWidgetItem(makeTypeDot(dotColor), label, m_list);
			item->setData(kRoleVarId, v.id);
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
			const QString baseTip = QStringLiteral("Drag onto canvas or double-click for Get/Set %1").arg(v.name);
			item->setToolTip(v.tooltip.isEmpty() ? baseTip : (v.tooltip + QStringLiteral("\n") + baseTip));
			if (v.id == selectedId)
				m_list->setCurrentItem(item);
		}
	}

	m_list->blockSignals(blocked);
}

void MyBlueprintPanel::detachModel()
{
	if (m_model)
	{
		disconnect(m_model, nullptr, this, nullptr);
		m_model = nullptr;
	}
}

void MyBlueprintPanel::onAddFunction()
{
	if (!m_model)
		return;
	const QString newId = m_model->addFunctionGraph(QStringLiteral("NewFunction"));
	for (int i = 0; i < m_funcList->count(); ++i)
	{
		if (m_funcList->item(i)->data(kRoleGraphId).toString() == newId)
		{
			m_funcList->setCurrentRow(i);
			break;
		}
	}
	Q_EMIT functionOpenRequested(newId);
	Q_EMIT functionSelected(newId);
}

void MyBlueprintPanel::onRemoveSelectedFunction()
{
	if (!m_model)
		return;
	QListWidgetItem *cur = m_funcList->currentItem();
	if (!cur || cur->data(kRoleIsEventGraph).toBool())
		return;
	const QString graphId = cur->data(kRoleGraphId).toString();
	if (m_model->removeFunctionGraph(graphId))
		Q_EMIT classSettingsRequested();
}

void MyBlueprintPanel::onFunctionSelectionChanged()
{
	QListWidgetItem *cur = m_funcList->currentItem();
	if (!cur)
		return;
	m_eventList->clearSelection();
	m_list->clearSelection();
	if (cur->data(kRoleIsEventGraph).toBool())
	{
		Q_EMIT classSettingsRequested();
		return;
	}
	const QString graphId = cur->data(kRoleGraphId).toString();
	if (!graphId.isEmpty())
		Q_EMIT functionSelected(graphId);
}

void MyBlueprintPanel::onFunctionItemDoubleClicked(QListWidgetItem *item)
{
	if (!item)
		return;
	const QString graphId = item->data(kRoleGraphId).toString();
	if (!graphId.isEmpty())
		Q_EMIT functionOpenRequested(graphId);
}

void MyBlueprintPanel::onAddEventDispatcher()
{
	if (!m_model)
		return;

	Core::EventDispatcherDecl decl;
	decl.name = QStringLiteral("OnCustomDispatcher");
	const QString newId = m_model->addEventDispatcher(std::move(decl));
	for (int i = 0; i < m_eventList->count(); ++i)
	{
		if (m_eventList->item(i)->data(kRoleDispatcherId).toString() == newId)
		{
			m_eventList->setCurrentRow(i);
			break;
		}
	}
	Q_EMIT eventDispatcherSelected(newId);
}

void MyBlueprintPanel::onRemoveSelectedEventDispatcher()
{
	if (!m_model)
		return;
	QListWidgetItem *cur = m_eventList->currentItem();
	if (!cur)
		return;
	const QString dispId = cur->data(kRoleDispatcherId).toString();
	if (m_model->removeEventDispatcher(dispId))
		Q_EMIT classSettingsRequested();
}

void MyBlueprintPanel::onEventSelectionChanged()
{
	QListWidgetItem *cur = m_eventList->currentItem();
	if (!cur)
		return;
	m_funcList->clearSelection();
	m_list->clearSelection();
	const QString dispId = cur->data(kRoleDispatcherId).toString();
	if (!dispId.isEmpty())
		Q_EMIT eventDispatcherSelected(dispId);
}

void MyBlueprintPanel::onEventItemDoubleClicked(QListWidgetItem *item)
{
	if (!item)
		return;
	const QString dispId = item->data(kRoleDispatcherId).toString();
	if (!dispId.isEmpty())
		Q_EMIT eventDispatcherDoubleClicked(dispId);
}

void MyBlueprintPanel::onAddVariable()
{
	if (!m_model)
		return;

	Core::VariableDecl decl;
	decl.name = QStringLiteral("newVar");
	decl.typeId = QStringLiteral("core.float");
	decl.defaultValue = 0.0;
	decl.showInEditor = true;
	const QString newId = m_model->addVariable(std::move(decl));

	for (int i = 0; i < m_list->count(); ++i)
	{
		if (m_list->item(i)->data(kRoleVarId).toString() == newId)
		{
			m_list->setCurrentRow(i);
			break;
		}
	}
	Q_EMIT variableSelected(newId);
}

void MyBlueprintPanel::onRemoveSelectedVariable()
{
	if (!m_model)
		return;
	QListWidgetItem *cur = m_list->currentItem();
	if (!cur)
		return;
	const QString varId = cur->data(kRoleVarId).toString();
	if (m_model->removeVariable(varId))
		Q_EMIT classSettingsRequested();
}

void MyBlueprintPanel::onSelectionChanged()
{
	QListWidgetItem *cur = m_list->currentItem();
	if (!cur)
		return;
	m_funcList->clearSelection();
	m_eventList->clearSelection();
	const QString varId = cur->data(kRoleVarId).toString();
	if (!varId.isEmpty())
		Q_EMIT variableSelected(varId);
}

void MyBlueprintPanel::onItemDoubleClicked(QListWidgetItem *item)
{
	if (!item)
		return;
	const QString varId = item->data(kRoleVarId).toString();
	if (!varId.isEmpty())
		Q_EMIT variableDoubleClicked(varId);
}

void MyBlueprintPanel::onFunctionContextMenu(const QPoint &pos)
{
	if (!m_funcList)
		return;
	QListWidgetItem *item = m_funcList->itemAt(pos);
	if (!item)
		return;
	m_funcList->setCurrentItem(item);

	const QString graphId = item->data(kRoleGraphId).toString();
	const bool isEventGraph = item->data(kRoleIsEventGraph).toBool();
	if (graphId.isEmpty())
		return;

	QMenu menu(this);
	if (isEventGraph)
	{
		menu.addAction(QStringLiteral("Open EventGraph"), this, [this, graphId]() {
			Q_EMIT functionOpenRequested(graphId);
		});
	}
	else
	{
		menu.addAction(QStringLiteral("Open Graph"), this, [this, graphId]() {
			Q_EMIT functionOpenRequested(graphId);
		});
		menu.addAction(QStringLiteral("Find References"), this, [this, graphId]() {
			Q_EMIT findFunctionReferencesRequested(graphId);
		});
		menu.addSeparator();
		menu.addAction(QStringLiteral("Delete Function"), this, [this, graphId]() {
			if (m_model && m_model->removeFunctionGraph(graphId))
				Q_EMIT classSettingsRequested();
		});
	}
	menu.exec(m_funcList->viewport()->mapToGlobal(pos));
}

void MyBlueprintPanel::onEventContextMenu(const QPoint &pos)
{
	if (!m_eventList)
		return;
	QListWidgetItem *item = m_eventList->itemAt(pos);
	if (!item)
		return;
	m_eventList->setCurrentItem(item);

	const QString dispId = item->data(kRoleDispatcherId).toString();
	if (dispId.isEmpty())
		return;

	QMenu menu(this);
	menu.addAction(QStringLiteral("Find References"), this, [this, dispId]() {
		Q_EMIT findEventDispatcherReferencesRequested(dispId);
	});
	menu.addSeparator();
	menu.addAction(QStringLiteral("Delete Event Dispatcher"), this, [this, dispId]() {
		if (m_model && m_model->removeEventDispatcher(dispId))
			Q_EMIT classSettingsRequested();
	});
	menu.exec(m_eventList->viewport()->mapToGlobal(pos));
}

void MyBlueprintPanel::onVariableContextMenu(const QPoint &pos)
{
	if (!m_list)
		return;
	QListWidgetItem *item = m_list->itemAt(pos);
	if (!item)
		return;
	m_list->setCurrentItem(item);

	const QString varId = item->data(kRoleVarId).toString();
	if (varId.isEmpty())
		return;

	QMenu menu(this);
	menu.addAction(QStringLiteral("Find References"), this, [this, varId]() {
		Q_EMIT findVariableReferencesRequested(varId);
	});
	menu.addSeparator();
	menu.addAction(QStringLiteral("Delete Variable"), this, [this, varId]() {
		if (m_model && m_model->removeVariable(varId))
			Q_EMIT classSettingsRequested();
	});
	menu.exec(m_list->viewport()->mapToGlobal(pos));
}

} // namespace LogicGraph::Editor
