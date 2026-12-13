#pragma once

#include "BlueprintGraph.h"
#include "NodeCatalog.h"
#include "TypeSystem.h"

#include <QString>

#include <vector>

namespace LogicGraph::Core
{

struct CollapseResult
{
	bool ok = false;
	QString error;
	QString newGraphId;
	QString newGraphName;
	quint64 callNodeId = 0;
	bool isPure = false;
	int inputCount = 0;
	int outputCount = 0;
};

CollapseResult collapseSelectionToFunction(
	BlueprintDocument &doc,
	const QString &sourceGraphId,
	const std::vector<quint64> &selectedNodeIds,
	const std::vector<quint64> &selectedCommentIds,
	const QString &functionBaseName,
	const TypeRegistry &types,
	const NodeCatalog &catalog);

} // namespace LogicGraph::Core
