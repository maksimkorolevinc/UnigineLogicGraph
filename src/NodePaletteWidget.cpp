#include "NodePaletteWidget.h"

#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <vector>

namespace LogicGraph
{

namespace
{
constexpr int kRoleNodeTypeName = Qt::UserRole + 1;
}

DraggableNodeTree::DraggableNodeTree(QWidget *parent)
	: QTreeWidget(parent)
{
	setHeaderHidden(true);
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
	setIndentation(14);
	setAnimated(true);
}

QStringList DraggableNodeTree::mimeTypes() const
{
	return {QString::fromLatin1(kNodeTypeMimeFormat)};
}

QMimeData *DraggableNodeTree::mimeData(const QList<QTreeWidgetItem *> &items) const
{
	if (items.isEmpty())
		return nullptr;

	const QString nodeType = items.first()->data(0, kRoleNodeTypeName).toString();
	if (nodeType.isEmpty())
		return nullptr;

	auto *mime = new QMimeData();
	mime->setData(QString::fromLatin1(kNodeTypeMimeFormat), nodeType.toUtf8());
	return mime;
}

NodePaletteWidget::NodePaletteWidget(
	std::shared_ptr<QtNodes::NodeDelegateModelRegistry> registry,
	QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(6);

	auto *header = new QLabel(QStringLiteral("Nodes (drag or double-click)"), this);
	header->setStyleSheet(QStringLiteral("QLabel { font-weight: bold; color: #d6dce6; font-size: 11px; }"));

	m_searchBox = new QLineEdit(this);
	m_searchBox->setPlaceholderText(QStringLiteral("Search nodes..."));
	m_searchBox->setClearButtonEnabled(true);

	m_tree = new DraggableNodeTree(this);

	auto *hint = new QLabel(
		QStringLiteral("Tip: drag & drop .cs files from\nUNIGINE Asset Browser or Explorer\nstraight onto the grid."),
		this);
	hint->setWordWrap(true);
	hint->setStyleSheet(QStringLiteral("QLabel { color: #8c95a6; font-size: 10px; }"));

	layout->addWidget(header);
	layout->addWidget(m_searchBox);
	layout->addWidget(m_tree, 1);
	layout->addWidget(hint);

	setMinimumWidth(190);
	setMaximumWidth(280);

	populate(registry);

	connect(m_searchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onFilterChanged);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onItemDoubleClicked);
}

void NodePaletteWidget::populate(const std::shared_ptr<QtNodes::NodeDelegateModelRegistry> &registry)
{
	m_tree->clear();
	if (!registry)
		return;

	std::map<QString, std::vector<QString>> byCategory;
	for (const auto &entry : registry->registeredModelsCategoryAssociation())
	{
		byCategory[entry.second].push_back(entry.first);
	}

	for (auto &[category, names] : byCategory)
	{
		std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) {
			return a.compare(b, Qt::CaseInsensitive) < 0;
		});

		auto *catItem = new QTreeWidgetItem(m_tree);
		catItem->setText(0, category);
		catItem->setFlags(catItem->flags() & ~(Qt::ItemIsDragEnabled | Qt::ItemIsSelectable));
		QFont boldFont = catItem->font(0);
		boldFont.setBold(true);
		catItem->setFont(0, boldFont);

		for (const QString &nodeName : names)
		{
			auto *nodeItem = new QTreeWidgetItem(catItem);
			nodeItem->setText(0, nodeName);
			nodeItem->setData(0, kRoleNodeTypeName, nodeName);
			nodeItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
		}
	}

	m_tree->expandAll();
}

void NodePaletteWidget::onFilterChanged(const QString &text)
{
	const int topCount = m_tree->topLevelItemCount();
	for (int i = 0; i < topCount; ++i)
	{
		QTreeWidgetItem *catItem = m_tree->topLevelItem(i);
		bool anyVisible = false;

		for (int j = 0; j < catItem->childCount(); ++j)
		{
			QTreeWidgetItem *child = catItem->child(j);
			const bool match = text.isEmpty() || child->text(0).contains(text, Qt::CaseInsensitive);
			child->setHidden(!match);
			if (match)
				anyVisible = true;
		}

		catItem->setHidden(!anyVisible);
		if (anyVisible)
			catItem->setExpanded(true);
	}
}

void NodePaletteWidget::onItemDoubleClicked(QTreeWidgetItem *item, int)
{
	if (!item)
		return;
	const QString nodeType = item->data(0, kRoleNodeTypeName).toString();
	if (!nodeType.isEmpty())
	{
		Q_EMIT nodeDoubleClicked(nodeType);
	}
}

} // namespace LogicGraph
