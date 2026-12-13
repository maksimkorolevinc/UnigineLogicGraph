#include "NodePaletteWidget.h"
#include "editor/BlueprintGraphModel.h"

#include <UnigineEngine.h>

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace LogicGraph
{

namespace
{

constexpr int kRoleDescriptorId = Qt::UserRole + 1;
constexpr int kRoleScriptPath = Qt::UserRole + 2;

QIcon makeColorDotIcon(const QColor &color)
{
	QPixmap pm(10, 10);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawEllipse(1, 1, 8, 8);
	return QIcon(pm);
}

bool filterTreeRecursive(QTreeWidgetItem *item, const QString &text)
{
	if (!item)
		return false;

	const QString descId = item->data(0, kRoleDescriptorId).toString();
	if (!descId.isEmpty())
	{
		const bool match = text.isEmpty() ||
			item->text(0).contains(text, Qt::CaseInsensitive) ||
			descId.contains(text, Qt::CaseInsensitive) ||
			item->toolTip(0).contains(text, Qt::CaseInsensitive);
		item->setHidden(!match);
		return match;
	}

	bool anyVisibleChild = false;
	for (int i = 0; i < item->childCount(); ++i)
	{
		if (filterTreeRecursive(item->child(i), text))
			anyVisibleChild = true;
	}
	item->setHidden(!anyVisibleChild);
	if (anyVisibleChild && !text.isEmpty())
		item->setExpanded(true);
	return anyVisibleChild;
}

} // namespace

// ---- DraggableNodeTree ----

DraggableNodeTree::DraggableNodeTree(QWidget *parent)
	: QTreeWidget(parent)
{
	setHeaderHidden(true);
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
	setIndentation(14);
	setUniformRowHeights(true);
}

QStringList DraggableNodeTree::mimeTypes() const
{
	return {QString::fromLatin1(kNodeTypeMimeFormat)};
}

QMimeData *DraggableNodeTree::mimeData(const QList<QTreeWidgetItem *> &items) const
{
	if (items.isEmpty())
		return nullptr;

	const QString descId = items.first()->data(0, kRoleDescriptorId).toString();
	if (descId.isEmpty())
		return nullptr;

	auto *mime = new QMimeData();
	mime->setData(QString::fromLatin1(kNodeTypeMimeFormat), descId.toUtf8());
	return mime;
}

// ---- DraggableScriptTree ----

DraggableScriptTree::DraggableScriptTree(QWidget *parent)
	: QTreeWidget(parent)
{
	setHeaderHidden(true);
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
	setIndentation(12);
	setUniformRowHeights(true);
}

QStringList DraggableScriptTree::mimeTypes() const
{
	return {QStringLiteral("text/uri-list")};
}

QMimeData *DraggableScriptTree::mimeData(const QList<QTreeWidgetItem *> &items) const
{
	if (items.isEmpty())
		return nullptr;

	const QString path = items.first()->data(0, kRoleScriptPath).toString();
	if (path.isEmpty())
		return nullptr;

	auto *mime = new QMimeData();
	mime->setUrls({QUrl::fromLocalFile(path)});
	return mime;
}

// ---- NodePaletteWidget ----

NodePaletteWidget::NodePaletteWidget(
	Editor::BlueprintGraphModel *model,
	QWidget *parent)
	: QWidget(parent)
	, m_model(model)
{
	auto *rootLayout = new QVBoxLayout(this);
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSpacing(0);

	m_tabs = new QTabWidget(this);

	// --- Tab 1: Blueprint Nodes ---
	auto *nodesTab = new QWidget(this);
	auto *nodesLayout = new QVBoxLayout(nodesTab);
	nodesLayout->setContentsMargins(6, 6, 6, 6);
	nodesLayout->setSpacing(6);

	m_nodeSearchBox = new QLineEdit(nodesTab);
	m_nodeSearchBox->setPlaceholderText(QStringLiteral("Search nodes (3200+ UNIGINE API)..."));
	m_nodeSearchBox->setClearButtonEnabled(true);

	m_nodeTree = new DraggableNodeTree(nodesTab);

	nodesLayout->addWidget(m_nodeSearchBox);
	nodesLayout->addWidget(m_nodeTree, 1);

	// --- Tab 2: Project C# Scripts ---
	auto *scriptsTab = new QWidget(this);
	auto *scriptsLayout = new QVBoxLayout(scriptsTab);
	scriptsLayout->setContentsMargins(6, 6, 6, 6);
	scriptsLayout->setSpacing(6);

	auto *scriptTopRow = new QHBoxLayout();
	scriptTopRow->setContentsMargins(0, 0, 0, 0);
	scriptTopRow->setSpacing(4);

	m_scriptSearchBox = new QLineEdit(scriptsTab);
	m_scriptSearchBox->setPlaceholderText(QStringLiteral("Filter .cs scripts..."));
	m_scriptSearchBox->setClearButtonEnabled(true);
	m_scriptSearchBox->setMinimumWidth(60);

	auto *refreshBtn = new QToolButton(scriptsTab);
	refreshBtn->setText(QStringLiteral("Refresh"));
	refreshBtn->setAutoRaise(true);
	refreshBtn->setProperty("lgCompact", true);
	refreshBtn->setFixedHeight(22);
	connect(refreshBtn, &QToolButton::clicked, this, &NodePaletteWidget::refreshProjectScripts);

	auto *indexBtn = new QToolButton(scriptsTab);
	indexBtn->setText(QStringLiteral("Index C#"));
	indexBtn->setToolTip(QStringLiteral("Index compiled C# project components into Blueprint nodes"));
	indexBtn->setAutoRaise(true);
	indexBtn->setProperty("lgCompact", true);
	indexBtn->setFixedHeight(22);
	connect(indexBtn, &QToolButton::clicked, this, &NodePaletteWidget::indexProjectRequested);

	scriptTopRow->addWidget(m_scriptSearchBox, 1);
	scriptTopRow->addWidget(refreshBtn);
	scriptTopRow->addWidget(indexBtn);

	m_scriptTree = new DraggableScriptTree(scriptsTab);

	scriptsLayout->addLayout(scriptTopRow);
	scriptsLayout->addWidget(m_scriptTree, 1);

	m_tabs->addTab(nodesTab, QStringLiteral("Nodes"));
	m_tabs->addTab(scriptsTab, QStringLiteral("Project C#"));
	rootLayout->addWidget(m_tabs);

	connect(m_nodeSearchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onNodeFilterChanged);
	connect(m_scriptSearchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onScriptFilterChanged);
	connect(m_nodeTree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onNodeItemDoubleClicked);
	connect(m_scriptTree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onScriptItemDoubleClicked);

	if (m_model)
		connect(m_model, &Editor::BlueprintGraphModel::catalogReloaded, this, &NodePaletteWidget::reloadCatalog);

	populateNodes();
	refreshProjectScripts();
}

void NodePaletteWidget::reloadCatalog()
{
	populateNodes();
	if (!m_nodeSearchBox->text().isEmpty())
		onNodeFilterChanged(m_nodeSearchBox->text());
}

void NodePaletteWidget::detachModel()
{
	if (m_model)
	{
		disconnect(m_model, nullptr, this, nullptr);
		m_model = nullptr;
	}
}

void NodePaletteWidget::populateNodes()
{
	m_nodeTree->setUpdatesEnabled(false);
	m_nodeTree->clear();

	if (!m_model)
	{
		m_nodeTree->setUpdatesEnabled(true);
		return;
	}

	QHash<QString, QTreeWidgetItem *> groupCache;
	auto getOrCreateGroup = [&](const QString &categoryPath) -> QTreeWidgetItem * {
		const QStringList parts = categoryPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
		if (parts.isEmpty())
			return nullptr;

		QString acc;
		QTreeWidgetItem *parent = nullptr;
		for (const QString &part : parts)
		{
			acc = acc.isEmpty() ? part : (acc + QLatin1Char('/') + part);
			if (groupCache.contains(acc))
			{
				parent = groupCache.value(acc);
				continue;
			}
			auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_nodeTree);
			item->setText(0, part);
			item->setFlags(Qt::ItemIsEnabled);
			QFont f = item->font(0);
			f.setBold(true);
			item->setFont(0, f);
			groupCache.insert(acc, item);
			parent = item;
		}
		return parent;
	};

	for (const Core::NodeDescriptor *desc : m_model->catalog().allNodes())
	{
		if (!desc)
			continue;
		if (desc->id == QStringLiteral("core.var.get") ||
			desc->id == QStringLiteral("core.var.set") ||
			desc->id == QStringLiteral("core.func.entry") ||
			desc->id == QStringLiteral("core.func.call") ||
			desc->id == QStringLiteral("core.func.return"))
		{
			continue;
		}

		const QString cat = desc->category.isEmpty() ? QStringLiteral("Misc") : desc->category;
		QTreeWidgetItem *group = getOrCreateGroup(cat);
		auto *leaf = group ? new QTreeWidgetItem(group) : new QTreeWidgetItem(m_nodeTree);
		leaf->setText(0, desc->title);
		if (!desc->tooltip.isEmpty())
			leaf->setToolTip(0, desc->tooltip);
		const QColor dotColor = desc->headerColorHex.isEmpty() ? QColor(120, 140, 168) : QColor(desc->headerColorHex);
		leaf->setIcon(0, makeColorDotIcon(dotColor));
		leaf->setData(0, kRoleDescriptorId, desc->id);
		leaf->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
	}

	// Keep core categories open and large UNIGINE/* API subtree collapsed by default
	for (int i = 0; i < m_nodeTree->topLevelItemCount(); ++i)
	{
		QTreeWidgetItem *top = m_nodeTree->topLevelItem(i);
		const QString name = top->text(0);
		top->setExpanded(
			name == QStringLiteral("Events") ||
			name == QStringLiteral("Flow Control") ||
			name == QStringLiteral("Math") ||
			name == QStringLiteral("Logic"));
	}

	m_nodeTree->setUpdatesEnabled(true);
}

void NodePaletteWidget::refreshProjectScripts()
{
	m_scriptTree->clear();

	QStringList scanRoots;
	if (Unigine::Engine *engine = Unigine::Engine::get())
	{
		const QString appPath = QString::fromUtf8(engine->getAppPath());
		const QString dataPath = QString::fromUtf8(engine->getDataPath());

		auto addDir = [&](const QString &dirPath) {
			if (dirPath.isEmpty())
				return;
			QFileInfo fi(dirPath);
			QString resolved = fi.isAbsolute() ? fi.absoluteFilePath()
											   : QDir(appPath).cleanPath(QDir(appPath).filePath(dirPath));
			if (QDir(resolved).exists() && !scanRoots.contains(resolved))
				scanRoots << resolved;
		};

		addDir(dataPath);
		if (!appPath.isEmpty())
		{
			addDir(QDir(appPath).cleanPath(QDir(appPath).filePath(QStringLiteral("../data"))));
			addDir(QDir(appPath).cleanPath(QDir(appPath).filePath(QStringLiteral("../source"))));
		}
	}

	QSet<QString> seenFiles;
	const QIcon csIcon = makeColorDotIcon(QColor(86, 194, 128));

	for (const QString &root : scanRoots)
	{
		QDir rootDir(root);
		const QString rootLabel = rootDir.dirName();
		QDirIterator it(root, {QStringLiteral("*.cs")}, QDir::Files, QDirIterator::Subdirectories);
		QList<QPair<QString, QString>> found;
		while (it.hasNext())
		{
			const QString absPath = QFileInfo(it.next()).absoluteFilePath();
			if (absPath.contains(QStringLiteral("/obj/"), Qt::CaseInsensitive) ||
				absPath.contains(QStringLiteral("/bin/"), Qt::CaseInsensitive) ||
				seenFiles.contains(absPath))
			{
				continue;
			}
			seenFiles.insert(absPath);
			found.push_back({rootDir.relativeFilePath(absPath), absPath});
		}

		std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
			return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
		});

		if (!found.isEmpty())
		{
			auto *groupItem = new QTreeWidgetItem(m_scriptTree);
			groupItem->setText(0, QStringLiteral("%1/ (%2)").arg(rootLabel).arg(found.size()));
			groupItem->setFlags(groupItem->flags() & ~(Qt::ItemIsDragEnabled | Qt::ItemIsSelectable));
			QFont bf = groupItem->font(0);
			bf.setBold(true);
			groupItem->setFont(0, bf);

			for (const auto &pair : found)
			{
				auto *item = new QTreeWidgetItem(groupItem);
				item->setText(0, QFileInfo(pair.second).fileName());
				item->setToolTip(0, pair.second);
				item->setIcon(0, csIcon);
				item->setData(0, kRoleScriptPath, pair.second);
				item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
			}
		}
	}

	if (m_scriptTree->topLevelItemCount() == 0)
	{
		auto *emptyItem = new QTreeWidgetItem(m_scriptTree);
		emptyItem->setText(0, QStringLiteral("No .cs files found in project"));
		emptyItem->setFlags(Qt::NoItemFlags);
	}

	m_scriptTree->expandAll();
}

void NodePaletteWidget::onNodeFilterChanged(const QString &text)
{
	m_nodeTree->setUpdatesEnabled(false);
	const QString trimmed = text.trimmed();
	for (int i = 0; i < m_nodeTree->topLevelItemCount(); ++i)
		filterTreeRecursive(m_nodeTree->topLevelItem(i), trimmed);
	m_nodeTree->setUpdatesEnabled(true);
}

void NodePaletteWidget::onScriptFilterChanged(const QString &text)
{
	for (int i = 0; i < m_scriptTree->topLevelItemCount(); ++i)
	{
		QTreeWidgetItem *groupItem = m_scriptTree->topLevelItem(i);
		bool anyVisible = false;
		for (int j = 0; j < groupItem->childCount(); ++j)
		{
			QTreeWidgetItem *child = groupItem->child(j);
			const bool match = text.isEmpty() ||
				child->text(0).contains(text, Qt::CaseInsensitive) ||
				child->toolTip(0).contains(text, Qt::CaseInsensitive);
			child->setHidden(!match);
			if (match)
				anyVisible = true;
		}
		groupItem->setHidden(!anyVisible);
		if (anyVisible)
			groupItem->setExpanded(true);
	}
}

void NodePaletteWidget::onNodeItemDoubleClicked(QTreeWidgetItem *item, int)
{
	if (!item)
		return;
	const QString descId = item->data(0, kRoleDescriptorId).toString();
	if (!descId.isEmpty())
		Q_EMIT nodeDoubleClicked(descId);
}

void NodePaletteWidget::onScriptItemDoubleClicked(QTreeWidgetItem *item, int)
{
	if (!item)
		return;
	const QString path = item->data(0, kRoleScriptPath).toString();
	if (!path.isEmpty())
		Q_EMIT scriptDoubleClicked(path);
}

} // namespace LogicGraph
