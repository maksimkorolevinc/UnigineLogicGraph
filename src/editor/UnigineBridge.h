#pragma once

#include <UnigineProperties.h>

#include <QString>
#include <QStringList>

#include <vector>

namespace LogicGraph::Editor::UnigineBridge
{

struct AttachResult
{
	bool ok = false;
	int attachedCount = 0;
	int alreadyAttachedCount = 0;
	QStringList attachedNodeNames;
	QString error;
};

QString resolvedProjectDataDir();
QString toVirtualAssetPath(const QString &absoluteDiskPath);
QString resolveVirtualToDisk(const QString &virtualPath);
bool notifyAssetSaved(const QString &absoluteDiskPath);

Unigine::PropertyPtr findCompiledComponentProperty(
	const QString &className,
	const QString &csVirtualPath = {},
	const QString &propertyGuidHint = {});

bool isComponentCompiled(
	const QString &className,
	const QString &csVirtualPath = {},
	const QString &propertyGuidHint = {});

std::vector<int> selectedSceneNodeIds();
QStringList selectedSceneNodeNames();

AttachResult attachPropertyToNodes(
	const Unigine::PropertyPtr &prop,
	const std::vector<int> &nodeIds);

QString selectedBlueprintAssetPathFromEditor();

} // namespace LogicGraph::Editor::UnigineBridge
