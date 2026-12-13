#include "NodePaletteWidget.h"
#include "editor/BlueprintGraphModel.h"
#include "editor/UnigineBridge.h"

#include <UnigineEngine.h>

#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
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
constexpr int kRoleBlueprintPath = Qt::UserRole + 3;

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

bool filterProjectTreeRecursive(QTreeWidgetItem *item, const QString &text)
{
	if (!item)
		return false;

	const QString path = !item->data(0, kRoleBlueprintPath).toString().isEmpty()
		? item->data(0, kRoleBlueprintPath).toString()
		: item->data(0, kRoleScriptPath).toString();
	if (!path.isEmpty())
	{
		const bool match = text.isEmpty() ||
			item->text(0).contains(text, Qt::CaseInsensitive) ||
			item->toolTip(0).contains(text, Qt::CaseInsensitive);
		item->setHidden(!match);
		return match;
	}

	if (item->childCount() == 0)
	{
		item->setHidden(!text.isEmpty());
		return text.isEmpty();
	}

	bool anyVisibleChild = false;
	for (int i = 0; i < item->childCount(); ++i)
	{
		if (filterProjectTreeRecursive(item->child(i), text))
			anyVisibleChild = true;
	}
	item->setHidden(!anyVisibleChild);
	if (anyVisibleChild)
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

	QString path = items.first()->data(0, kRoleScriptPath).toString();
	if (path.isEmpty())
		path = items.first()->data(0, kRoleBlueprintPath).toString();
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

	// --- Tab: Blueprint Nodes ---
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

	// --- Tab: Project Assets (.ugraph Blueprints & .cs Scripts) ---
	auto *projectTab = new QWidget(this);
	auto *projectLayout = new QVBoxLayout(projectTab);
	projectLayout->setContentsMargins(6, 6, 6, 6);
	projectLayout->setSpacing(6);

	auto *projectTopRow = new QHBoxLayout();
	projectTopRow->setContentsMargins(0, 0, 0, 0);
	projectTopRow->setSpacing(4);

	m_projectSearchBox = new QLineEdit(projectTab);
	m_projectSearchBox->setPlaceholderText(QStringLiteral("Filter blueprints & C#..."));
	m_projectSearchBox->setClearButtonEnabled(true);
	m_projectSearchBox->setMinimumWidth(60);

	auto *newBpBtn = new QToolButton(projectTab);
	newBpBtn->setText(QStringLiteral("+ New"));
	newBpBtn->setToolTip(QStringLiteral("Create a new Blueprint asset inside project data/"));
	newBpBtn->setAutoRaise(true);
	newBpBtn->setProperty("lgCompact", true);
	newBpBtn->setFixedHeight(22);
	connect(newBpBtn, &QToolButton::clicked, this, &NodePaletteWidget::newBlueprintRequested);

	auto *refreshBtn = new QToolButton(projectTab);
	refreshBtn->setText(QStringLiteral("Refresh"));
	refreshBtn->setToolTip(QStringLiteral("Refresh project Blueprints and C# scripts"));
	refreshBtn->setAutoRaise(true);
	refreshBtn->setProperty("lgCompact", true);
	refreshBtn->setFixedHeight(22);
	connect(refreshBtn, &QToolButton::clicked, this, &NodePaletteWidget::refreshProjectAssets);

	projectTopRow->addWidget(m_projectSearchBox, 1);
	projectTopRow->addWidget(newBpBtn);
	projectTopRow->addWidget(refreshBtn);

	m_projectTree = new DraggableScriptTree(projectTab);
	m_projectTree->setContextMenuPolicy(Qt::CustomContextMenu);

	projectLayout->addLayout(projectTopRow);
	projectLayout->addWidget(m_projectTree, 1);

	m_tabs->addTab(nodesTab, QStringLiteral("Nodes"));
	m_tabs->addTab(projectTab, QStringLiteral("Project"));
	rootLayout->addWidget(m_tabs);

	connect(m_nodeSearchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onNodeFilterChanged);
	connect(m_projectSearchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onProjectFilterChanged);
	connect(m_nodeTree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onNodeItemDoubleClicked);
	connect(m_projectTree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onProjectItemDoubleClicked);
	connect(m_projectTree, &QWidget::customContextMenuRequested, this, &NodePaletteWidget::onProjectContextMenu);

	if (m_model)
		connect(m_model, &Editor::BlueprintGraphModel::catalogReloaded, this, &NodePaletteWidget::reloadCatalog);

	populateNodes();
	refreshProjectAssets();
}

void NodePaletteWidget::prependPrimaryTab(QWidget *tab, const QString &title)
{
	if (!m_tabs || !tab)
		return;
	m_tabs->insertTab(0, tab, title);
	m_tabs->setCurrentIndex(0);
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
			desc->id == QStringLiteral("core.func.return") ||
			desc->id == QStringLiteral("core.event.call_dispatcher") ||
			desc->id == QStringLiteral("core.event.bind_dispatcher"))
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
			name == QStringLiteral("Time") ||
			name == QStringLiteral("Math") ||
			name == QStringLiteral("Logic"));
	}

	m_nodeTree->setUpdatesEnabled(true);
}

void NodePaletteWidget::refreshProjectAssets()
{
	if (!m_projectTree)
		return;

	m_projectTree->setUpdatesEnabled(false);
	m_projectTree->clear();

	// 1. Blueprints (.ugraph) inside data/
	auto *bpRoot = new QTreeWidgetItem(m_projectTree);
	bpRoot->setText(0, QStringLiteral("Blueprints (.ugraph)"));
	bpRoot->setFlags(Qt::ItemIsEnabled);
	{
		QFont bf = bpRoot->font(0);
		bf.setBold(true);
		bpRoot->setFont(0, bf);
	}

	const QString dataDir = Editor::UnigineBridge::resolvedProjectDataDir();
	if (!dataDir.isEmpty() && QDir(dataDir).exists())
	{
		QDir rootDir(dataDir);
		QDirIterator it(dataDir, {QStringLiteral("*.ugraph")}, QDir::Files, QDirIterator::Subdirectories);

		struct BpEntry
		{
			QString relDir;
			QString absPath;
			QString fileName;
			QString className;
			bool compiled = false;
		};
		QList<BpEntry> entries;

		while (it.hasNext())
		{
			const QString absPath = QFileInfo(it.next()).absoluteFilePath();
			if (absPath.contains(QStringLiteral("/.runtimes/"), Qt::CaseInsensitive) ||
				absPath.contains(QStringLiteral("/obj/"), Qt::CaseInsensitive) ||
				absPath.contains(QStringLiteral("/bin/"), Qt::CaseInsensitive))
			{
				continue;
			}

			QString className;
			QString propertyGuid;
			QFile f(absPath);
			if (f.open(QIODevice::ReadOnly))
			{
				const QJsonDocument doc = QJsonDocument::fromJson(f.read(32768));
				if (doc.isObject())
				{
					const QJsonObject obj = doc.object();
					className = obj.value(QStringLiteral("className")).toString();
					propertyGuid = obj.value(QStringLiteral("propertyGuid")).toString();
				}
			}

			QString rel = rootDir.relativeFilePath(QFileInfo(absPath).absolutePath());
			rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
			if (rel == QStringLiteral("."))
				rel = QStringLiteral("data/");
			else
				rel += QLatin1Char('/');

			BpEntry entry;
			entry.relDir = rel;
			entry.absPath = absPath;
			entry.fileName = QFileInfo(absPath).fileName();
			entry.className = className;
			entry.compiled = !className.isEmpty() &&
				Editor::UnigineBridge::isComponentCompiled(className, QString(), propertyGuid);
			entries.push_back(std::move(entry));
		}

		std::sort(entries.begin(), entries.end(), [](const BpEntry &a, const BpEntry &b) {
			const int dirCmp = a.relDir.compare(b.relDir, Qt::CaseInsensitive);
			if (dirCmp != 0)
				return dirCmp < 0;
			return a.fileName.compare(b.fileName, Qt::CaseInsensitive) < 0;
		});

		const QIcon readyIcon = makeColorDotIcon(QColor(147, 215, 59));
		const QIcon draftIcon = makeColorDotIcon(QColor(140, 144, 152));
		QHash<QString, QTreeWidgetItem *> groups;

		for (const BpEntry &e : entries)
		{
			QTreeWidgetItem *groupItem = groups.value(e.relDir, nullptr);
			if (!groupItem)
			{
				groupItem = new QTreeWidgetItem(bpRoot);
				groupItem->setText(0, e.relDir);
				groupItem->setFlags(Qt::ItemIsEnabled);
				QFont bf = groupItem->font(0);
				bf.setBold(true);
				groupItem->setFont(0, bf);
				groups.insert(e.relDir, groupItem);
			}

			const QString baseStem = QFileInfo(e.fileName).completeBaseName();
			QString label = e.fileName;
			if (!e.className.isEmpty() && e.className.compare(baseStem, Qt::CaseInsensitive) != 0)
				label += QStringLiteral("  (%1)").arg(e.className);

			auto *item = new QTreeWidgetItem(groupItem);
			item->setText(0, label);
			item->setIcon(0, e.compiled ? readyIcon : draftIcon);
			item->setData(0, kRoleBlueprintPath, e.absPath);
			item->setToolTip(
				0,
				QStringLiteral("%1\nClass: %2\nStatus: %3\nDouble-click to open")
					.arg(e.absPath, e.className.isEmpty() ? QStringLiteral("-") : e.className, e.compiled ? QStringLiteral("Compiled") : QStringLiteral("Not compiled")));
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
		}
	}

	if (bpRoot->childCount() == 0)
	{
		auto *emptyItem = new QTreeWidgetItem(bpRoot);
		emptyItem->setText(0, QStringLiteral("No .ugraph files in data/ — click '+ New'"));
		emptyItem->setFlags(Qt::NoItemFlags);
	}

	// 2. Project C# Scripts (.cs)
	auto *csRoot = new QTreeWidgetItem(m_projectTree);
	csRoot->setText(0, QStringLiteral("C# Scripts (.cs)"));
	csRoot->setFlags(Qt::ItemIsEnabled);
	{
		QFont bf = csRoot->font(0);
		bf.setBold(true);
		csRoot->setFont(0, bf);
	}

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
			auto *groupItem = new QTreeWidgetItem(csRoot);
			groupItem->setText(0, QStringLiteral("%1/ (%2)").arg(rootLabel).arg(found.size()));
			groupItem->setFlags(Qt::ItemIsEnabled);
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

	if (csRoot->childCount() == 0)
	{
		auto *emptyItem = new QTreeWidgetItem(csRoot);
		emptyItem->setText(0, QStringLiteral("No .cs files found in project"));
		emptyItem->setFlags(Qt::NoItemFlags);
	}

	m_projectTree->expandAll();
	m_projectTree->setUpdatesEnabled(true);

	if (m_projectSearchBox && !m_projectSearchBox->text().isEmpty())
		onProjectFilterChanged(m_projectSearchBox->text());
}

void NodePaletteWidget::refreshProjectBlueprints()
{
	refreshProjectAssets();
}

void NodePaletteWidget::refreshProjectScripts()
{
	refreshProjectAssets();
}

void NodePaletteWidget::onNodeFilterChanged(const QString &text)
{
	m_nodeTree->setUpdatesEnabled(false);
	const QString trimmed = text.trimmed();
	for (int i = 0; i < m_nodeTree->topLevelItemCount(); ++i)
		filterTreeRecursive(m_nodeTree->topLevelItem(i), trimmed);
	m_nodeTree->setUpdatesEnabled(true);
}

void NodePaletteWidget::onProjectFilterChanged(const QString &text)
{
	if (!m_projectTree)
		return;
	m_projectTree->setUpdatesEnabled(false);
	const QString trimmed = text.trimmed();
	for (int i = 0; i < m_projectTree->topLevelItemCount(); ++i)
		filterProjectTreeRecursive(m_projectTree->topLevelItem(i), trimmed);
	m_projectTree->setUpdatesEnabled(true);
}

void NodePaletteWidget::onNodeItemDoubleClicked(QTreeWidgetItem *item, int)
{
	if (!item)
		return;
	const QString descId = item->data(0, kRoleDescriptorId).toString();
	if (!descId.isEmpty())
		Q_EMIT nodeDoubleClicked(descId);
}

void NodePaletteWidget::onProjectItemDoubleClicked(QTreeWidgetItem *item, int)
{
	if (!item)
		return;
	const QString bpPath = item->data(0, kRoleBlueprintPath).toString();
	if (!bpPath.isEmpty())
	{
		Q_EMIT blueprintDoubleClicked(bpPath);
		return;
	}
	const QString csPath = item->data(0, kRoleScriptPath).toString();
	if (!csPath.isEmpty())
		Q_EMIT scriptDoubleClicked(csPath);
}

void NodePaletteWidget::onProjectContextMenu(const QPoint &pos)
{
	if (!m_projectTree)
		return;

	QTreeWidgetItem *item = m_projectTree->itemAt(pos);
	const QString bpPath = item ? item->data(0, kRoleBlueprintPath).toString() : QString();
	const QString csPath = item ? item->data(0, kRoleScriptPath).toString() : QString();
	const QString anyPath = !bpPath.isEmpty() ? bpPath : csPath;

	QMenu menu(this);
	QAction *openBpAct = nullptr;
	QAction *openCsAct = nullptr;
	QAction *showDirAct = nullptr;
	if (!bpPath.isEmpty())
		openBpAct = menu.addAction(QStringLiteral("Open Blueprint"));
	else if (!csPath.isEmpty())
		openCsAct = menu.addAction(QStringLiteral("Open C# File"));

	if (!anyPath.isEmpty())
	{
		showDirAct = menu.addAction(QStringLiteral("Show in Explorer"));
		menu.addSeparator();
	}

	QAction *newAct = menu.addAction(QStringLiteral("New Blueprint..."));
	QAction *indexAct = menu.addAction(QStringLiteral("Index Project C#"));

	QAction *chosen = menu.exec(m_projectTree->viewport()->mapToGlobal(pos));
	if (!chosen)
		return;
	if (chosen == openBpAct && !bpPath.isEmpty())
		Q_EMIT blueprintDoubleClicked(bpPath);
	else if (chosen == openCsAct && !csPath.isEmpty())
		Q_EMIT scriptDoubleClicked(csPath);
	else if (chosen == showDirAct && !anyPath.isEmpty())
		QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(anyPath).absolutePath()));
	else if (chosen == newAct)
		Q_EMIT newBlueprintRequested();
	else if (chosen == indexAct)
		Q_EMIT indexProjectRequested();
}

} // namespace LogicGraph
