#include "UnigineBridge.h"

#include <UnigineEngine.h>
#include <UnigineFileSystem.h>
#include <UnigineGUID.h>
#include <UnigineLog.h>
#include <UnigineNode.h>
#include <UnigineWorld.h>

#include <editor/UnigineActions.h>
#include <editor/UnigineAssetManager.h>
#include <editor/UnigineSelection.h>
#include <editor/UnigineSelector.h>
#include <editor/UnigineUndo.h>

#include <QDir>
#include <QFileInfo>

#include <memory>
#include <utility>

namespace LogicGraph::Editor::UnigineBridge
{

namespace
{

QString nodeDisplayName(const Unigine::NodePtr &node, int fallbackId)
{
	if (!node)
		return QStringLiteral("Node #%1").arg(fallbackId);
	const char *raw = node->getName();
	if (raw && raw[0] != '\0')
		return QString::fromUtf8(raw);
	return QStringLiteral("Node #%1").arg(node->getID());
}

int findNodePropertySlot(const Unigine::NodePtr &node, const Unigine::PropertyPtr &targetProp)
{
	if (!node || !targetProp)
		return -1;

	const int direct = node->findProperty(targetProp);
	if (direct >= 0)
		return direct;

	const Unigine::UGUID targetGuid = targetProp->getGUID();
	const int count = node->getNumProperties();
	for (int i = 0; i < count; ++i)
	{
		const Unigine::PropertyPtr slotProp = node->getProperty(i);
		if (!slotProp)
			continue;
		if (slotProp->getGUID() == targetGuid || slotProp->isParent(targetGuid))
			return i;
	}
	return -1;
}

int findNodePropertySlotByGuid(const Unigine::NodePtr &node, const Unigine::UGUID &instanceGuid)
{
	if (!node || !instanceGuid.isValid())
		return -1;
	const int count = node->getNumProperties();
	for (int i = 0; i < count; ++i)
	{
		const Unigine::PropertyPtr slotProp = node->getProperty(i);
		if (slotProp && slotProp->getGUID() == instanceGuid)
			return i;
	}
	return -1;
}

class AttachBlueprintPropertyAction final : public UnigineEditor::Action
{
public:
	AttachBlueprintPropertyAction(
		Unigine::UGUID basePropGuid,
		std::vector<int> targetNodeIds,
		std::shared_ptr<int> appliedOut)
		: m_basePropGuid(basePropGuid)
		, m_targetNodeIds(std::move(targetNodeIds))
		, m_appliedOut(std::move(appliedOut))
	{
	}

	void apply() override
	{
		m_addedSlots.clear();
		if (m_appliedOut)
			*m_appliedOut = 0;
		if (!Unigine::World::isLoaded() || !Unigine::Properties::isInitialized())
			return;

		const Unigine::PropertyPtr baseProp = Unigine::Properties::findPropertyByGUID(m_basePropGuid);
		if (!baseProp)
			return;

		for (int nodeId : m_targetNodeIds)
		{
			Unigine::NodePtr node = Unigine::World::getNodeByID(nodeId);
			if (!node)
				continue;
			if (findNodePropertySlot(node, baseProp) >= 0)
				continue;

			const int slot = node->addProperty(baseProp);
			if (slot >= 0)
			{
				const Unigine::PropertyPtr slotProp = node->getProperty(slot);
				m_addedSlots.push_back({nodeId, slotProp ? slotProp->getGUID() : Unigine::UGUID()});
			}
		}

		if (m_appliedOut)
			*m_appliedOut = static_cast<int>(m_addedSlots.size());
		UnigineEditor::SelectionAction::refreshSelection();
	}

	void undo() override
	{
		if (!Unigine::World::isLoaded())
			return;

		const Unigine::PropertyPtr baseProp = Unigine::Properties::isInitialized()
			? Unigine::Properties::findPropertyByGUID(m_basePropGuid)
			: Unigine::PropertyPtr();

		for (auto it = m_addedSlots.rbegin(); it != m_addedSlots.rend(); ++it)
		{
			Unigine::NodePtr node = Unigine::World::getNodeByID(it->nodeId);
			if (!node)
				continue;

			int slot = findNodePropertySlotByGuid(node, it->instanceGuid);
			if (slot < 0 && baseProp)
				slot = findNodePropertySlot(node, baseProp);
			if (slot >= 0)
				node->removeProperty(slot);
		}

		m_addedSlots.clear();
		UnigineEditor::SelectionAction::refreshSelection();
	}

	void redo() override
	{
		apply();
	}

	bool validate() override
	{
		return Unigine::Properties::isInitialized() &&
			Unigine::Properties::findPropertyByGUID(m_basePropGuid) != nullptr;
	}

	bool modifiesWorld() const override
	{
		return true;
	}

	int appliedCount() const { return static_cast<int>(m_addedSlots.size()); }

private:
	struct AddedSlot
	{
		int nodeId = 0;
		Unigine::UGUID instanceGuid;
	};

	Unigine::UGUID m_basePropGuid;
	std::vector<int> m_targetNodeIds;
	std::vector<AddedSlot> m_addedSlots;
	std::shared_ptr<int> m_appliedOut;
};

} // namespace

QString resolvedProjectDataDir()
{
	if (Unigine::Engine *engine = Unigine::Engine::get())
	{
		const QString rawData = QString::fromUtf8(engine->getDataPath());
		const QString rawApp = QString::fromUtf8(engine->getAppPath());
		if (!rawData.isEmpty())
		{
			QFileInfo fi(rawData);
			if (fi.isAbsolute() && fi.isDir())
				return QDir::cleanPath(fi.absoluteFilePath());
			if (!rawApp.isEmpty())
			{
				const QString combined = QDir(rawApp).cleanPath(QDir(rawApp).filePath(rawData));
				if (QDir(combined).exists())
					return QDir::cleanPath(QFileInfo(combined).absoluteFilePath());
			}
			if (QDir(rawData).exists())
				return QDir::cleanPath(QFileInfo(rawData).absoluteFilePath());
		}
		if (!rawApp.isEmpty())
		{
			const QString fallback = QDir(rawApp).cleanPath(QDir(rawApp).filePath(QStringLiteral("../data")));
			if (QDir(fallback).exists())
				return QDir::cleanPath(QFileInfo(fallback).absoluteFilePath());
		}
	}

	const Unigine::String dataRoot = Unigine::FileSystem::getAbsolutePath("");
	if (!dataRoot.empty())
		return QDir::cleanPath(QFileInfo(QString::fromUtf8(dataRoot.get())).absoluteFilePath());

	return QDir::cleanPath(QDir::currentPath());
}

QString toVirtualAssetPath(const QString &absoluteDiskPath)
{
	if (absoluteDiskPath.isEmpty())
		return {};

	const QString dataRoot = resolvedProjectDataDir();
	if (dataRoot.isEmpty())
		return {};

	const QDir dataDir(dataRoot);
	const QString cleanAbs = QDir::cleanPath(QFileInfo(absoluteDiskPath).absoluteFilePath());
	QString rel = dataDir.relativeFilePath(cleanAbs);
	rel.replace(QLatin1Char('\\'), QLatin1Char('/'));

	if (rel.isEmpty() || rel == QStringLiteral(".") || rel.startsWith(QStringLiteral("../")) || rel == QStringLiteral(".."))
		return {};

	if (QDir::isAbsolutePath(rel))
		return {};

	while (rel.startsWith(QLatin1Char('/')))
		rel.remove(0, 1);
	return rel;
}

QString resolveVirtualToDisk(const QString &virtualPath)
{
	QString rel = virtualPath.trimmed();
	rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (rel.startsWith(QLatin1Char('/')))
		rel.remove(0, 1);
	if (rel.isEmpty())
		return {};

	if (QFileInfo(rel).isAbsolute() && QFileInfo::exists(rel))
		return QDir::cleanPath(QFileInfo(rel).absoluteFilePath());

	const QString dataRoot = resolvedProjectDataDir();
	if (dataRoot.isEmpty())
		return {};

	QString candidate = QDir(dataRoot).filePath(rel);
	if (QFileInfo::exists(candidate))
		return QDir::cleanPath(QFileInfo(candidate).absoluteFilePath());

	if (rel.startsWith(QStringLiteral("data/"), Qt::CaseInsensitive))
	{
		candidate = QDir(dataRoot).filePath(rel.mid(5));
		if (QFileInfo::exists(candidate))
			return QDir::cleanPath(QFileInfo(candidate).absoluteFilePath());
	}

	return {};
}

bool notifyAssetSaved(const QString &absoluteDiskPath)
{
	if (!UnigineEditor::AssetManager::isInitialized())
		return false;

	const QString vpath = toVirtualAssetPath(absoluteDiskPath);
	if (vpath.isEmpty())
		return false;

	const QByteArray utf8 = vpath.toUtf8();
	if (UnigineEditor::AssetManager::isAsset(utf8.constData()))
		return UnigineEditor::AssetManager::reimportAssetAsync(utf8.constData());
	return UnigineEditor::AssetManager::importAssetAsync(utf8.constData());
}

Unigine::PropertyPtr findCompiledComponentProperty(
	const QString &className,
	const QString &csVirtualPath,
	const QString &propertyGuidHint)
{
	if (!Unigine::Properties::isInitialized())
		return {};

	if (!csVirtualPath.isEmpty() && UnigineEditor::AssetManager::isInitialized())
	{
		const Unigine::Vector<Unigine::UGUID> runtimes =
			UnigineEditor::AssetManager::getRuntimeGUIDs(csVirtualPath.toUtf8().constData());
		for (const Unigine::UGUID &rtGuid : runtimes)
		{
			if (!rtGuid.isValid())
				continue;
			if (Unigine::PropertyPtr p = Unigine::Properties::findPropertyByGUID(rtGuid))
				return p;
			if (Unigine::PropertyPtr p = Unigine::Properties::findPropertyByFileGUID(rtGuid))
				return p;
		}
	}

	if (!propertyGuidHint.isEmpty())
	{
		const Unigine::UGUID hintGuid(propertyGuidHint.toUtf8().constData());
		if (hintGuid.isValid())
		{
			if (Unigine::PropertyPtr p = Unigine::Properties::findPropertyByGUID(hintGuid))
				return p;
		}
	}

	if (!className.trimmed().isEmpty())
	{
		if (Unigine::PropertyPtr p = Unigine::Properties::findProperty(className.trimmed().toUtf8().constData()))
			return p;
	}

	return {};
}

bool isComponentCompiled(
	const QString &className,
	const QString &csVirtualPath,
	const QString &propertyGuidHint)
{
	return findCompiledComponentProperty(className, csVirtualPath, propertyGuidHint) != nullptr;
}

std::vector<int> selectedSceneNodeIds()
{
	std::vector<int> ids;
	const UnigineEditor::SelectorNodes *sel = UnigineEditor::Selection::getSelectorNodes();
	if (!sel || sel->empty())
		return ids;

	for (const Unigine::NodePtr &node : sel->getNodes())
	{
		if (node)
			ids.push_back(node->getID());
	}
	return ids;
}

QStringList selectedSceneNodeNames()
{
	QStringList names;
	const UnigineEditor::SelectorNodes *sel = UnigineEditor::Selection::getSelectorNodes();
	if (!sel || sel->empty())
		return names;

	for (const Unigine::NodePtr &node : sel->getNodes())
	{
		if (node)
			names.push_back(nodeDisplayName(node, node->getID()));
	}
	return names;
}

AttachResult attachPropertyToNodes(
	const Unigine::PropertyPtr &prop,
	const std::vector<int> &nodeIds)
{
	AttachResult res;
	if (!Unigine::World::isLoaded())
	{
		res.error = QStringLiteral("No world is loaded in the Editor.");
		return res;
	}
	if (!Unigine::Properties::isInitialized() || !prop)
	{
		res.error = QStringLiteral("Compiled component property is not registered yet.");
		return res;
	}
	if (nodeIds.empty())
	{
		res.error = QStringLiteral("Select one or more nodes in World Hierarchy or Viewport first.");
		return res;
	}

	std::vector<int> toAttach;
	QStringList toAttachNames;
	for (int id : nodeIds)
	{
		Unigine::NodePtr node = Unigine::World::getNodeByID(id);
		if (!node)
			continue;
		if (findNodePropertySlot(node, prop) >= 0)
		{
			++res.alreadyAttachedCount;
			continue;
		}
		toAttach.push_back(id);
		toAttachNames.push_back(nodeDisplayName(node, id));
	}

	if (toAttach.empty())
	{
		res.ok = true;
		return res;
	}

	auto appliedCount = std::make_shared<int>(0);
	auto *action = new AttachBlueprintPropertyAction(prop->getGUID(), std::move(toAttach), appliedCount);
	UnigineEditor::Undo::apply(action);
	res.attachedCount = *appliedCount;
	res.attachedNodeNames = toAttachNames;
	res.ok = (res.attachedCount > 0 || res.alreadyAttachedCount > 0);
	if (!res.ok)
		res.error = QStringLiteral("Could not attach property to selected nodes.");
	return res;
}

QString selectedBlueprintAssetPathFromEditor()
{
	if (!UnigineEditor::AssetManager::isInitialized())
		return {};

	const UnigineEditor::SelectorGUIDs *sel = UnigineEditor::Selection::getSelectorRuntimes();
	if (!sel || sel->empty())
		return {};

	for (const Unigine::UGUID &guid : sel->getGUIDs())
	{
		if (!guid.isValid())
			continue;
		const Unigine::String assetVPath = UnigineEditor::AssetManager::getAssetPathFromGUID(guid);
		if (assetVPath.empty())
			continue;
		const QString qv = QString::fromUtf8(assetVPath.get());
		if (qv.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive))
		{
			const QString disk = resolveVirtualToDisk(qv);
			if (!disk.isEmpty())
				return disk;
		}
	}

	return {};
}

} // namespace LogicGraph::Editor::UnigineBridge
