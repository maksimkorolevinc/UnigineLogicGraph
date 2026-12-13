#include "BlueprintGraphicsScene.h"
#include "BlueprintGraphModel.h"
#include "BlueprintPainters.h"
#include "CommentBoxGraphicsItem.h"
#include "../core/BlueprintClipboard.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>
#include <map>
#include <vector>

namespace LogicGraph::Editor
{

namespace
{

constexpr int kRoleDescriptorId = Qt::UserRole + 1;
constexpr int kRoleVariableId = Qt::UserRole + 2;
constexpr int kRoleGraphId = Qt::UserRole + 3;
constexpr int kRoleDispatcherId = Qt::UserRole + 4;
constexpr int kMaxDisplayedMenuNodes = 220;

QIcon makeDotIcon(const QColor &color)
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

bool isTopLevelExpandedByDefault(const QString &catPath)
{
	return catPath == QStringLiteral("Events") ||
		catPath == QStringLiteral("Flow Control") ||
		catPath == QStringLiteral("Arrays") ||
		catPath == QStringLiteral("Time") ||
		catPath == QStringLiteral("Variables") ||
		catPath == QStringLiteral("Functions") ||
		catPath.startsWith(QStringLiteral("Math"));
}

class SearchBoxEnterFilter final : public QObject
{
public:
	SearchBoxEnterFilter(QTreeWidget *tree, std::function<void()> onActivate, QObject *parent)
		: QObject(parent)
		, m_tree(tree)
		, m_onActivate(std::move(onActivate))
	{
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() == QEvent::KeyPress)
		{
			auto *ke = static_cast<QKeyEvent *>(event);
			if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
			{
				m_onActivate();
				return true;
			}
			if (ke->key() == Qt::Key_Down && m_tree)
			{
				m_tree->setFocus();
				return true;
			}
		}
		return false;
	}

private:
	QTreeWidget *m_tree = nullptr;
	std::function<void()> m_onActivate;
};

} // namespace

BlueprintGraphicsScene::BlueprintGraphicsScene(BlueprintGraphModel &graphModel, QObject *parent)
	: QtNodes::BasicGraphicsScene(graphModel, parent)
	, m_bpModel(graphModel)
{
	setNodePainter(std::make_unique<BlueprintNodePainter>());
	setConnectionPainter(std::make_unique<BlueprintConnectionPainter>());
	setGroupingEnabled(false);
	undoStack().setUndoLimit(1);

	connect(&m_bpModel, &BlueprintGraphModel::aboutToRebuildNodePorts, this, [this](QtNodes::NodeId nodeId) {
		m_pendingReselectNodeId = nodeId;
		m_rebuildingPorts = true;
	});
	connect(&m_bpModel, &QtNodes::AbstractGraphModel::modelReset, this, &BlueprintGraphicsScene::onAfterModelReset);
	connect(&m_bpModel, &BlueprintGraphModel::commentsChanged, this, &BlueprintGraphicsScene::syncCommentBoxes);
	connect(&m_bpModel, &BlueprintGraphModel::commentBoxUpdated, this, [this](quint64 commentId) {
		if (auto *item = m_commentItems.value(commentId).data())
			item->syncFromModel();
	});

	syncCommentBoxes();
}

void BlueprintGraphicsScene::onAfterModelReset()
{
	// QGraphicsScene::clear() already destroyed scene items during BasicGraphicsScene::onModelReset
	m_commentItems.clear();
	syncCommentBoxes();
	if (m_pendingReselectNodeId != QtNodes::InvalidNodeId)
	{
		if (auto *ngo = nodeGraphicsObject(m_pendingReselectNodeId))
			ngo->setSelected(true);
		m_pendingReselectNodeId = QtNodes::InvalidNodeId;
	}
	m_rebuildingPorts = false;
}

void BlueprintGraphicsScene::syncCommentBoxes()
{
	const auto &comments = m_bpModel.activeGraph().comments;
	QSet<quint64> validIds;
	for (const Core::CommentBox &c : comments)
		validIds.insert(c.id);

	for (auto it = m_commentItems.begin(); it != m_commentItems.end();)
	{
		if (!validIds.contains(it.key()) || it.value().isNull())
		{
			if (CommentBoxGraphicsItem *item = it.value().data())
			{
				removeItem(item);
				delete item;
			}
			it = m_commentItems.erase(it);
		}
		else
		{
			++it;
		}
	}

	for (const Core::CommentBox &c : comments)
	{
		if (auto *existing = m_commentItems.value(c.id).data())
		{
			existing->syncFromModel();
			continue;
		}
		auto *item = new CommentBoxGraphicsItem(m_bpModel, c.id);
		connect(item, &CommentBoxGraphicsItem::commentSelected, this, &BlueprintGraphicsScene::commentBoxSelected);
		addItem(item);
		m_commentItems.insert(c.id, item);
	}
}

std::vector<quint64> BlueprintGraphicsScene::selectedCommentIds() const
{
	std::vector<quint64> ids;
	for (auto it = m_commentItems.cbegin(); it != m_commentItems.cend(); ++it)
	{
		if (const CommentBoxGraphicsItem *item = it.value().data(); item && item->isSelected())
			ids.push_back(it.key());
	}
	return ids;
}

CommentBoxGraphicsItem *BlueprintGraphicsScene::commentGraphicsItem(quint64 commentId) const
{
	return m_commentItems.value(commentId).data();
}

void BlueprintGraphicsScene::selectCommentBox(quint64 commentId)
{
	clearSelection();
	if (auto *item = m_commentItems.value(commentId).data())
		item->setSelected(true);
}

void BlueprintGraphicsScene::selectItems(
	const std::vector<QtNodes::NodeId> &nodeIds,
	const std::vector<quint64> &commentIds)
{
	clearSelection();
	for (QtNodes::NodeId nid : nodeIds)
	{
		if (auto *ngo = nodeGraphicsObject(nid))
			ngo->setSelected(true);
	}
	for (quint64 cid : commentIds)
	{
		if (auto *item = m_commentItems.value(cid).data())
			item->setSelected(true);
	}
}

void BlueprintGraphicsScene::deleteSelectedCommentBoxes()
{
	const auto ids = selectedCommentIds();
	for (quint64 id : ids)
		m_bpModel.removeCommentBox(id);
}

QMenu *BlueprintGraphicsScene::createSceneMenu(QPointF const scenePos)
{
	return buildActionMenu(scenePos, QtNodes::InvalidNodeId, QtNodes::PortType::None, QtNodes::InvalidPortIndex);
}

void BlueprintGraphicsScene::showContextSensitiveMenu(
	QPointF const scenePos,
	QPoint const globalPos,
	QtNodes::NodeId srcNodeId,
	QtNodes::PortType srcPortType,
	QtNodes::PortIndex srcPortIndex)
{
	if (QMenu *menu = buildActionMenu(scenePos, srcNodeId, srcPortType, srcPortIndex))
		menu->exec(globalPos);
}

QMenu *BlueprintGraphicsScene::buildActionMenu(
	QPointF const scenePos,
	QtNodes::NodeId srcNodeId,
	QtNodes::PortType srcPortType,
	QtNodes::PortIndex srcPortIndex)
{
	Core::TypeId fromOutType;
	Core::TypeId toInType;
	QString headerText = QStringLiteral("All Actions");

	if (srcNodeId != QtNodes::InvalidNodeId && srcPortType != QtNodes::PortType::None)
	{
		if (auto pin = m_bpModel.pinDescriptor(srcNodeId, srcPortType, srcPortIndex))
		{
			const QString typeLabel = m_bpModel.types().displayNameForType(pin->typeId);
			if (srcPortType == QtNodes::PortType::Out)
			{
				fromOutType = pin->typeId;
				headerText = QStringLiteral("Actions accepting %1").arg(typeLabel);
			}
			else
			{
				toInType = pin->typeId;
				headerText = QStringLiteral("Actions providing %1").arg(typeLabel);
			}
		}
	}

	auto *menu = new QMenu();
	menu->setAttribute(Qt::WA_DeleteOnClose);

	auto *container = new QWidget(menu);
	container->setMinimumSize(340, 380);
	auto *layout = new QVBoxLayout(container);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(6);

	auto *headerLabel = new QLabel(headerText, container);
	QFont hdrFont = headerLabel->font();
	hdrFont.setBold(true);
	headerLabel->setFont(hdrFont);

	auto *searchBox = new QLineEdit(container);
	searchBox->setPlaceholderText(QStringLiteral("Search Blueprint actions..."));
	searchBox->setClearButtonEnabled(true);

	auto *tree = new QTreeWidget(container);
	tree->setHeaderHidden(true);
	tree->setIndentation(14);
	tree->setUniformRowHeights(true);

	auto *hintLabel = new QLabel(container);
	hintLabel->setStyleSheet(QStringLiteral("QLabel { color: #9a9da3; font-size: 10px; }"));

	layout->addWidget(headerLabel);

	if (srcNodeId == QtNodes::InvalidNodeId)
	{
		bool canPaste = false;
		if (const QClipboard *cb = QApplication::clipboard())
		{
			if (const QMimeData *mime = cb->mimeData())
			{
				const QString mimeFmt = QString::fromLatin1(Core::kClipboardMimeFormat);
				if (mime->hasFormat(mimeFmt) && Core::parseClipboardJson(mime->data(mimeFmt)).has_value())
					canPaste = true;
				else if (mime->hasText() && Core::parseClipboardJson(mime->text().toUtf8()).has_value())
					canPaste = true;
			}
		}
		if (canPaste)
		{
			auto *pasteBtn = new QPushButton(QStringLiteral("Paste (Ctrl+V)"), container);
			connect(pasteBtn, &QPushButton::clicked, menu, [this, menu, scenePos]() {
				menu->close();
				Q_EMIT pasteRequested(scenePos);
			});
			layout->addWidget(pasteBtn);
		}
	}

	layout->addWidget(searchBox);
	layout->addWidget(tree, 1);
	layout->addWidget(hintLabel);

	auto *widgetAction = new QWidgetAction(menu);
	widgetAction->setDefaultWidget(container);
	menu->addAction(widgetAction);

	auto activateItem = [this, menu, scenePos, srcNodeId, srcPortType, srcPortIndex, fromOutType](QTreeWidgetItem *item) {
		if (!item)
			return;
		const QString descId = item->data(0, kRoleDescriptorId).toString();
		if (descId.isEmpty())
			return;
		const QString varId = item->data(0, kRoleVariableId).toString();
		const QString graphId = item->data(0, kRoleGraphId).toString();
		const QString dispId = item->data(0, kRoleDispatcherId).toString();
		menu->close();
		spawnAndMaybeConnect(descId, varId, graphId, dispId, scenePos, srcNodeId, srcPortType, srcPortIndex, fromOutType);
	};

	auto populateTree = [this, tree, hintLabel, fromOutType, toInType](const QString &query) {
		tree->clear();
		const QString trimmed = query.trimmed();

		QHash<QString, QTreeWidgetItem *> groupCache;
		auto getOrCreateGroup = [&](const QString &categoryPath) -> QTreeWidgetItem * {
			const QStringList parts = categoryPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
			if (parts.isEmpty())
				return nullptr;

			QString acc;
			QTreeWidgetItem *parentItem = nullptr;
			for (const QString &part : parts)
			{
				acc = acc.isEmpty() ? part : (acc + QLatin1Char('/') + part);
				if (groupCache.contains(acc))
				{
					parentItem = groupCache.value(acc);
					continue;
				}
				auto *item = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(tree);
				item->setText(0, part);
				item->setFlags(Qt::ItemIsEnabled);
				QFont f = item->font(0);
				f.setBold(true);
				item->setFont(0, f);
				groupCache.insert(acc, item);
				parentItem = item;
			}
			return parentItem;
		};

		int shownCount = 0;
		bool truncated = false;
		QTreeWidgetItem *firstLeaf = nullptr;

		// 1. Variable Get/Set entries
		for (const Core::VariableDecl &v : m_bpModel.document().variables)
		{
			auto tryAddVarAction = [&](const QString &descId, const QString &title, bool compatible) {
				if (!compatible)
					return;
				if (!trimmed.isEmpty() && !title.contains(trimmed, Qt::CaseInsensitive) &&
					!QStringLiteral("Variables").contains(trimmed, Qt::CaseInsensitive))
				{
					return;
				}
				if (shownCount >= kMaxDisplayedMenuNodes)
				{
					truncated = true;
					return;
				}
				QTreeWidgetItem *group = getOrCreateGroup(QStringLiteral("Variables"));
				auto *leaf = group ? new QTreeWidgetItem(group) : new QTreeWidgetItem(tree);
				leaf->setText(0, title);
				leaf->setIcon(0, makeDotIcon(QColor(75, 143, 143)));
				leaf->setData(0, kRoleDescriptorId, descId);
				leaf->setData(0, kRoleVariableId, v.id);
				if (!firstLeaf)
					firstLeaf = leaf;
				++shownCount;
			};

			const bool canGet = (fromOutType.isEmpty() && (toInType.isEmpty() || m_bpModel.types().canConnect(v.typeId, toInType)));
			const bool canSet = (fromOutType.isEmpty() || fromOutType == QStringLiteral("core.exec") || m_bpModel.types().canConnect(fromOutType, v.typeId)) &&
				(toInType.isEmpty() || toInType == QStringLiteral("core.exec") || m_bpModel.types().canConnect(v.typeId, toInType));

			tryAddVarAction(QStringLiteral("core.var.get"), QStringLiteral("Get %1").arg(v.name), canGet);
			tryAddVarAction(QStringLiteral("core.var.set"), QStringLiteral("Set %1").arg(v.name), canSet);
		}

		// 2. User-defined Functions (Call + current function Return)
		for (const Core::FunctionGraph &fg : m_bpModel.document().graphs)
		{
			if (fg.isEventGraph)
				continue;

			const QString title = fg.isPure
				? QStringLiteral("Call %1 (Pure)").arg(fg.name)
				: QStringLiteral("Call %1").arg(fg.name);
			if (!trimmed.isEmpty() &&
				!fg.name.contains(trimmed, Qt::CaseInsensitive) &&
				!QStringLiteral("Functions").contains(trimmed, Qt::CaseInsensitive))
			{
				continue;
			}

			bool compatibleFromOut = fromOutType.isEmpty();
			if (!compatibleFromOut)
			{
				if (!fg.isPure && m_bpModel.types().canConnect(fromOutType, QStringLiteral("core.exec")))
				{
					compatibleFromOut = true;
				}
				else
				{
					for (const Core::FunctionParam &p : fg.inputs)
					{
						if (m_bpModel.types().canConnect(fromOutType, p.typeId))
						{
							compatibleFromOut = true;
							break;
						}
					}
				}
			}

			bool compatibleToIn = toInType.isEmpty();
			if (!compatibleToIn)
			{
				if (!fg.isPure && m_bpModel.types().canConnect(QStringLiteral("core.exec"), toInType))
				{
					compatibleToIn = true;
				}
				else
				{
					for (const Core::FunctionParam &p : fg.outputs)
					{
						if (m_bpModel.types().canConnect(p.typeId, toInType))
						{
							compatibleToIn = true;
							break;
						}
					}
				}
			}

			if (!compatibleFromOut || !compatibleToIn)
				continue;
			if (shownCount >= kMaxDisplayedMenuNodes)
			{
				truncated = true;
				break;
			}

			QTreeWidgetItem *group = getOrCreateGroup(QStringLiteral("Functions"));
			auto *leaf = group ? new QTreeWidgetItem(group) : new QTreeWidgetItem(tree);
			leaf->setText(0, title);
			leaf->setIcon(0, makeDotIcon(fg.isPure ? QColor(75, 143, 122) : QColor(71, 128, 157)));
			leaf->setData(0, kRoleDescriptorId, QStringLiteral("core.func.call"));
			leaf->setData(0, kRoleGraphId, fg.id);
			if (!firstLeaf)
				firstLeaf = leaf;
			++shownCount;
		}

		const Core::FunctionGraph &curGraph = m_bpModel.activeGraph();
		if (!curGraph.isEventGraph && toInType.isEmpty())
		{
			bool retCompatible = fromOutType.isEmpty() ||
				(!curGraph.isPure && m_bpModel.types().canConnect(fromOutType, QStringLiteral("core.exec")));
			if (!retCompatible)
			{
				for (const Core::FunctionParam &p : curGraph.outputs)
				{
					if (m_bpModel.types().canConnect(fromOutType, p.typeId))
					{
						retCompatible = true;
						break;
					}
				}
			}
			const QString retTitle = QStringLiteral("Return Node");
			if (retCompatible &&
				(trimmed.isEmpty() ||
					retTitle.contains(trimmed, Qt::CaseInsensitive) ||
					QStringLiteral("Functions").contains(trimmed, Qt::CaseInsensitive)) &&
				shownCount < kMaxDisplayedMenuNodes)
			{
				QTreeWidgetItem *group = getOrCreateGroup(QStringLiteral("Functions"));
				auto *leaf = group ? new QTreeWidgetItem(group) : new QTreeWidgetItem(tree);
				leaf->setText(0, retTitle);
				leaf->setIcon(0, makeDotIcon(QColor(118, 92, 154)));
				leaf->setData(0, kRoleDescriptorId, QStringLiteral("core.func.return"));
				if (!firstLeaf)
					firstLeaf = leaf;
				++shownCount;
			}
		}

		// 2b. Event Dispatchers (Call / Bind)
		for (const Core::EventDispatcherDecl &disp : m_bpModel.document().eventDispatchers)
		{
			auto tryAddDisp = [&](const QString &descId, const QString &title, bool compatible) {
				if (!compatible)
					return;
				if (!trimmed.isEmpty() && !title.contains(trimmed, Qt::CaseInsensitive) &&
					!QStringLiteral("Events").contains(trimmed, Qt::CaseInsensitive) &&
					!QStringLiteral("Dispatchers").contains(trimmed, Qt::CaseInsensitive))
				{
					return;
				}
				if (shownCount >= kMaxDisplayedMenuNodes)
				{
					truncated = true;
					return;
				}
				QTreeWidgetItem *group = getOrCreateGroup(QStringLiteral("Events/Dispatchers"));
				auto *leaf = group ? new QTreeWidgetItem(group) : new QTreeWidgetItem(tree);
				leaf->setText(0, title);
				leaf->setIcon(0, makeDotIcon(QColor(140, 62, 62)));
				leaf->setData(0, kRoleDescriptorId, descId);
				leaf->setData(0, kRoleDispatcherId, disp.id);
				if (!firstLeaf)
					firstLeaf = leaf;
				++shownCount;
			};

			bool callFromOut = fromOutType.isEmpty() || m_bpModel.types().canConnect(fromOutType, QStringLiteral("core.exec"));
			if (!callFromOut)
			{
				for (const Core::FunctionParam &p : disp.params)
				{
					if (m_bpModel.types().canConnect(fromOutType, p.typeId))
					{
						callFromOut = true;
						break;
					}
				}
			}
			const bool callToIn = toInType.isEmpty() || m_bpModel.types().canConnect(QStringLiteral("core.exec"), toInType);
			tryAddDisp(QStringLiteral("core.event.call_dispatcher"), QStringLiteral("Call %1").arg(disp.name), callFromOut && callToIn);

			const bool bindFromOut = fromOutType.isEmpty() || m_bpModel.types().canConnect(fromOutType, QStringLiteral("core.exec"));
			bool bindToIn = toInType.isEmpty() || m_bpModel.types().canConnect(QStringLiteral("core.exec"), toInType);
			if (!bindToIn)
			{
				for (const Core::FunctionParam &p : disp.params)
				{
					if (m_bpModel.types().canConnect(p.typeId, toInType))
					{
						bindToIn = true;
						break;
					}
				}
			}
			tryAddDisp(QStringLiteral("core.event.bind_dispatcher"), QStringLiteral("Bind %1").arg(disp.name), bindFromOut && bindToIn);
		}

		// 3. Catalog nodes
		const auto matches = m_bpModel.catalog().searchNodes(trimmed, &m_bpModel.types(), fromOutType, toInType);
		for (const Core::NodeDescriptor *desc : matches)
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

			if (!trimmed.isEmpty() && shownCount >= kMaxDisplayedMenuNodes)
			{
				truncated = true;
				break;
			}

			const QString cat = desc->category.isEmpty() ? QStringLiteral("Misc") : desc->category;
			QTreeWidgetItem *group = getOrCreateGroup(cat);
			auto *leaf = group ? new QTreeWidgetItem(group) : new QTreeWidgetItem(tree);
			leaf->setText(0, desc->title);
			if (!desc->tooltip.isEmpty())
				leaf->setToolTip(0, desc->tooltip);
			const QColor dotColor = desc->headerColorHex.isEmpty() ? QColor(120, 140, 168) : QColor(desc->headerColorHex);
			leaf->setIcon(0, makeDotIcon(dotColor));
			leaf->setData(0, kRoleDescriptorId, desc->id);
			if (!firstLeaf)
				firstLeaf = leaf;
			++shownCount;
		}

		if (trimmed.isEmpty())
		{
			for (int i = 0; i < tree->topLevelItemCount(); ++i)
			{
				QTreeWidgetItem *top = tree->topLevelItem(i);
				top->setExpanded(isTopLevelExpandedByDefault(top->text(0)));
			}
			hintLabel->setText(QStringLiteral("%1 actions — type to filter, Enter to add").arg(shownCount));
		}
		else
		{
			tree->expandAll();
			if (firstLeaf)
				tree->setCurrentItem(firstLeaf);
			hintLabel->setText(truncated
				? QStringLiteral("Showing first %1 matches — refine search").arg(kMaxDisplayedMenuNodes)
				: QStringLiteral("%1 matching action(s) — Enter to add").arg(shownCount));
		}
	};

	populateTree(QString());

	connect(searchBox, &QLineEdit::textChanged, tree, populateTree);
	connect(tree, &QTreeWidget::itemActivated, menu, [activateItem](QTreeWidgetItem *item, int) {
		activateItem(item);
	});
	connect(tree, &QTreeWidget::itemClicked, menu, [activateItem](QTreeWidgetItem *item, int) {
		if (!item->data(0, kRoleDescriptorId).toString().isEmpty())
			activateItem(item);
	});

	searchBox->installEventFilter(new SearchBoxEnterFilter(
		tree,
		[tree, activateItem]() {
			if (QTreeWidgetItem *cur = tree->currentItem())
				activateItem(cur);
		},
		searchBox));

	QTimer::singleShot(0, searchBox, [searchBox]() {
		searchBox->setFocus();
	});

	return menu;
}

void BlueprintGraphicsScene::spawnAndMaybeConnect(
	const QString &descriptorId,
	const QString &variableId,
	const QString &graphId,
	const QString &dispatcherId,
	const QPointF &scenePos,
	QtNodes::NodeId srcNodeId,
	QtNodes::PortType srcPortType,
	QtNodes::PortIndex srcPortIndex,
	const Core::TypeId &fromOutType)
{
	ScopedUndoTransaction tx(&m_bpModel, QStringLiteral("Add Node"));
	QJsonObject customProps;
	if (!variableId.isEmpty())
		customProps[QStringLiteral("variableId")] = variableId;
	if (!graphId.isEmpty())
		customProps[QStringLiteral("graphId")] = graphId;
	if (!dispatcherId.isEmpty())
		customProps[QStringLiteral("dispatcherId")] = dispatcherId;

	if (descriptorId == QStringLiteral("core.flow.switch_enum") && !fromOutType.isEmpty())
	{
		if (const Core::TypeDescriptor *td = m_bpModel.types().findType(fromOutType);
			td && td->valueEditorKind == QStringLiteral("enum"))
		{
			customProps[QStringLiteral("enumTypeId")] = fromOutType;
			QJsonArray seedCases;
			for (int i = 0; i < td->enumValues.size() && i < 8; ++i)
				seedCases.append(td->enumValues[i]);
			customProps[QStringLiteral("cases")] = seedCases;
		}
	}

	if (Core::isGenericArrayNodeId(descriptorId) &&
		srcNodeId != QtNodes::InvalidNodeId &&
		srcPortType != QtNodes::PortType::None)
	{
		if (const auto peerPin = m_bpModel.pinDescriptor(srcNodeId, srcPortType, srcPortIndex))
		{
			const Core::TypeId peerType = peerPin->typeId;
			if (Core::isArrayTypeId(peerType) && !m_bpModel.types().isWildcardType(Core::arrayElementTypeId(peerType)))
			{
				customProps[QStringLiteral("elementTypeId")] = Core::arrayElementTypeId(peerType);
			}
			else if (descriptorId == QStringLiteral("core.array.make") &&
					 !Core::isArrayTypeId(peerType) &&
					 !m_bpModel.types().isWildcardType(peerType) &&
					 peerType != QStringLiteral("core.exec"))
			{
				customProps[QStringLiteral("elementTypeId")] = peerType;
			}
		}
	}

	const QtNodes::NodeId newNodeId = m_bpModel.addNodeWithProperties(descriptorId, scenePos, customProps);

	if (newNodeId == QtNodes::InvalidNodeId ||
		srcNodeId == QtNodes::InvalidNodeId ||
		srcPortType == QtNodes::PortType::None)
	{
		return;
	}

	const QtNodes::PortType targetPortType = (srcPortType == QtNodes::PortType::Out)
		? QtNodes::PortType::In
		: QtNodes::PortType::Out;
	const unsigned int count = m_bpModel.nodeData(
		newNodeId,
		targetPortType == QtNodes::PortType::In ? QtNodes::NodeRole::InPortCount : QtNodes::NodeRole::OutPortCount).toUInt();

	for (QtNodes::PortIndex idx = 0; idx < count; ++idx)
	{
		const QtNodes::ConnectionId candidate = (srcPortType == QtNodes::PortType::Out)
			? QtNodes::ConnectionId{srcNodeId, srcPortIndex, newNodeId, idx}
			: QtNodes::ConnectionId{newNodeId, idx, srcNodeId, srcPortIndex};
		if (m_bpModel.connectionPossible(candidate))
		{
			m_bpModel.addConnection(candidate);
			break;
		}
	}
}

} // namespace LogicGraph::Editor
