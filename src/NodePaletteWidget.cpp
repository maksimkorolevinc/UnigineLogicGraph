#include "NodePaletteWidget.h"

#include <UnigineEngine.h>

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <vector>

namespace LogicGraph
{

namespace
{
constexpr int kRoleNodeTypeName = Qt::UserRole + 1;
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

QColor colorForCategory(const QString &cat)
{
	if (cat == QStringLiteral("Inputs")) return QColor(78, 178, 138);
	if (cat == QStringLiteral("Math")) return QColor(84, 152, 224);
	if (cat == QStringLiteral("Vector")) return QColor(72, 186, 214);
	if (cat == QStringLiteral("Logic")) return QColor(168, 108, 216);
	if (cat == QStringLiteral("String")) return QColor(204, 114, 178);
	if (cat == QStringLiteral("Flow / C#")) return QColor(224, 92, 98);
	if (cat == QStringLiteral("UNIGINE")) return QColor(232, 156, 68);
	if (cat == QStringLiteral("Debug")) return QColor(92, 186, 198);
	return QColor(160, 170, 184);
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

// ---- DraggableScriptTree ----

DraggableScriptTree::DraggableScriptTree(QWidget *parent)
	: QTreeWidget(parent)
{
	setHeaderHidden(true);
	setDragEnabled(true);
	setDragDropMode(QAbstractItemView::DragOnly);
	setSelectionMode(QAbstractItemView::SingleSelection);
	setIndentation(12);
	setAnimated(true);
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
	std::shared_ptr<QtNodes::NodeDelegateModelRegistry> registry,
	QWidget *parent)
	: QWidget(parent)
{
	auto *rootLayout = new QVBoxLayout(this);
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSpacing(0);

	m_tabs = new QTabWidget(this);

	// --- Tab 1: Nodes ---
	auto *nodesTab = new QWidget(this);
	auto *nodesLayout = new QVBoxLayout(nodesTab);
	nodesLayout->setContentsMargins(6, 6, 6, 6);
	nodesLayout->setSpacing(6);

	m_nodeSearchBox = new QLineEdit(nodesTab);
	m_nodeSearchBox->setPlaceholderText(QStringLiteral("Search nodes..."));
	m_nodeSearchBox->setClearButtonEnabled(true);

	m_nodeTree = new DraggableNodeTree(nodesTab);

	auto *nodeHint = new QLabel(QStringLiteral("Drag onto canvas or double-click"), nodesTab);
	nodeHint->setStyleSheet(QStringLiteral("QLabel { color: #848e9f; font-size: 10px; }"));

	nodesLayout->addWidget(m_nodeSearchBox);
	nodesLayout->addWidget(m_nodeTree, 1);
	nodesLayout->addWidget(nodeHint);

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

	auto *refreshBtn = new QPushButton(QStringLiteral("Refresh"), scriptsTab);
	refreshBtn->setFixedHeight(24);
	connect(refreshBtn, &QPushButton::clicked, this, &NodePaletteWidget::refreshProjectScripts);

	scriptTopRow->addWidget(m_scriptSearchBox, 1);
	scriptTopRow->addWidget(refreshBtn);

	m_scriptTree = new DraggableScriptTree(scriptsTab);

	auto *scriptHint = new QLabel(
		QStringLiteral("Drag or double-click any .cs file\nto convert it to a Logic Graph"),
		scriptsTab);
	scriptHint->setWordWrap(true);
	scriptHint->setStyleSheet(QStringLiteral("QLabel { color: #848e9f; font-size: 10px; }"));

	scriptsLayout->addLayout(scriptTopRow);
	scriptsLayout->addWidget(m_scriptTree, 1);
	scriptsLayout->addWidget(scriptHint);

	m_tabs->addTab(nodesTab, QStringLiteral("Nodes"));
	m_tabs->addTab(scriptsTab, QStringLiteral("Project C#"));

	rootLayout->addWidget(m_tabs);

	setMinimumWidth(210);
	setMaximumWidth(320);

	populateNodes(registry);
	refreshProjectScripts();

	connect(m_nodeSearchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onNodeFilterChanged);
	connect(m_nodeTree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onNodeItemDoubleClicked);
	connect(m_scriptSearchBox, &QLineEdit::textChanged, this, &NodePaletteWidget::onScriptFilterChanged);
	connect(m_scriptTree, &QTreeWidget::itemDoubleClicked, this, &NodePaletteWidget::onScriptItemDoubleClicked);
}

void NodePaletteWidget::populateNodes(const std::shared_ptr<QtNodes::NodeDelegateModelRegistry> &registry)
{
	m_nodeTree->clear();
	if (!registry)
		return;

	std::map<QString, std::vector<QString>> byCategory;
	for (const auto &entry : registry->registeredModelsCategoryAssociation())
	{
		byCategory[entry.second].push_back(entry.first);
	}

	const QStringList preferredOrder = {
		QStringLiteral("Inputs"),
		QStringLiteral("Math"),
		QStringLiteral("Vector"),
		QStringLiteral("Logic"),
		QStringLiteral("String"),
		QStringLiteral("Flow / C#"),
		QStringLiteral("UNIGINE"),
		QStringLiteral("Debug")
	};

	auto addCategoryGroup = [&](const QString &category, std::vector<QString> &names) {
		std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) {
			return a.compare(b, Qt::CaseInsensitive) < 0;
		});

		const QColor catColor = colorForCategory(category);
		auto *catItem = new QTreeWidgetItem(m_nodeTree);
		catItem->setText(0, QStringLiteral("%1 (%2)").arg(category).arg(names.size()));
		catItem->setIcon(0, makeColorDotIcon(catColor));
		catItem->setForeground(0, QBrush(catColor.lighter(120)));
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
	};

	QSet<QString> added;
	for (const QString &cat : preferredOrder)
	{
		auto it = byCategory.find(cat);
		if (it != byCategory.end())
		{
			addCategoryGroup(cat, it->second);
			added.insert(cat);
		}
	}
	for (auto &[cat, names] : byCategory)
	{
		if (!added.contains(cat))
			addCategoryGroup(cat, names);
	}

	m_nodeTree->expandAll();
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
		QTreeWidgetItem *groupItem = nullptr;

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
			groupItem = new QTreeWidgetItem(m_scriptTree);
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
	for (int i = 0; i < m_nodeTree->topLevelItemCount(); ++i)
	{
		QTreeWidgetItem *catItem = m_nodeTree->topLevelItem(i);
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
	const QString nodeType = item->data(0, kRoleNodeTypeName).toString();
	if (!nodeType.isEmpty())
		Q_EMIT nodeDoubleClicked(nodeType);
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
