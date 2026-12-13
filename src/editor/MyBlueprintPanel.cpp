#include "MyBlueprintPanel.h"
#include "BlueprintGraphModel.h"
#include "../LogicGraphView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace LogicGraph::Editor
{

namespace
{

constexpr int kRoleVarId = Qt::UserRole + 1;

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

MyBlueprintPanel::MyBlueprintPanel(BlueprintGraphModel *model, QWidget *parent)
	: QWidget(parent)
	, m_model(model)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(6, 6, 6, 6);
	root->setSpacing(6);

	auto *topRow = new QHBoxLayout();
	topRow->setContentsMargins(0, 0, 0, 0);
	topRow->setSpacing(4);

	auto *title = new QLabel(QStringLiteral("Variables"), this);
	title->setStyleSheet(QStringLiteral("QLabel { font-weight: 600; color: #dbe2ef; }"));

	auto *classBtn = new QPushButton(QStringLiteral("Class"), this);
	classBtn->setToolTip(QStringLiteral("Edit Blueprint Class Settings"));
	classBtn->setFixedHeight(22);

	auto *addBtn = new QPushButton(QStringLiteral("+"), this);
	addBtn->setToolTip(QStringLiteral("Add Variable"));
	addBtn->setFixedSize(24, 22);

	auto *delBtn = new QPushButton(QStringLiteral("-"), this);
	delBtn->setToolTip(QStringLiteral("Remove Selected Variable"));
	delBtn->setFixedSize(24, 22);

	topRow->addWidget(title, 1);
	topRow->addWidget(classBtn);
	topRow->addWidget(addBtn);
	topRow->addWidget(delBtn);

	m_list = new DraggableVariableList(this);
	auto *hint = new QLabel(QStringLiteral("Drag or double-click onto canvas"), this);
	hint->setStyleSheet(QStringLiteral("QLabel { color: #848e9f; font-size: 10px; }"));

	root->addLayout(topRow);
	root->addWidget(m_list, 1);
	root->addWidget(hint);

	connect(classBtn, &QPushButton::clicked, this, [this]() {
		m_list->clearSelection();
		Q_EMIT classSettingsRequested();
	});
	connect(addBtn, &QPushButton::clicked, this, &MyBlueprintPanel::onAddVariable);
	connect(delBtn, &QPushButton::clicked, this, &MyBlueprintPanel::onRemoveSelectedVariable);
	connect(m_list, &QListWidget::itemSelectionChanged, this, &MyBlueprintPanel::onSelectionChanged);
	connect(m_list, &QListWidget::itemDoubleClicked, this, &MyBlueprintPanel::onItemDoubleClicked);

	if (m_model)
		connect(m_model, &BlueprintGraphModel::variablesChanged, this, &MyBlueprintPanel::refresh);

	refresh();
}

void MyBlueprintPanel::refresh()
{
	QString selectedId;
	if (QListWidgetItem *cur = m_list->currentItem())
		selectedId = cur->data(kRoleVarId).toString();

	const bool blocked = m_list->blockSignals(true);
	m_list->clear();

	if (m_model)
	{
		for (const Core::VariableDecl &v : m_model->document().variables)
		{
			const Core::TypeDescriptor *td = m_model->types().findType(v.typeId);
			const QString typeName = td ? td->displayName : v.typeId;
			const QColor dotColor = (td && QColor(td->colorHex).isValid())
				? QColor(td->colorHex)
				: QColor(154, 164, 180);

			QString label = QStringLiteral("%1 : %2").arg(v.name, typeName);
			if (v.showInEditor)
				label += QStringLiteral("  [Editor]");

			auto *item = new QListWidgetItem(makeTypeDot(dotColor), label, m_list);
			item->setData(kRoleVarId, v.id);
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
			if (!v.tooltip.isEmpty())
				item->setToolTip(v.tooltip);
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

} // namespace LogicGraph::Editor
