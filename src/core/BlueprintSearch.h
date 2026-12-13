#pragma once

#include "BlueprintGraph.h"
#include "NodeCatalog.h"
#include "TypeSystem.h"

#include <QString>

#include <vector>

namespace LogicGraph::Core
{

enum class SearchTargetKind
{
	Node,
	Comment
};

struct SearchMatch
{
	QString graphId;
	QString graphName;
	SearchTargetKind targetKind = SearchTargetKind::Node;
	quint64 targetId = 0;
	QString title;
	QString detail;
	QString category;
};

QString resolveNodeDisplayTitle(
	const BlueprintDocument &doc,
	const FunctionGraph &graph,
	const NodeInstance &node,
	const TypeRegistry &types,
	const NodeCatalog &catalog);

std::vector<SearchMatch> searchBlueprint(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &query);

std::vector<SearchMatch> findVariableReferences(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &variableId);

std::vector<SearchMatch> findFunctionReferences(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &graphId);

std::vector<SearchMatch> findEventDispatcherReferences(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &dispatcherId);

} // namespace LogicGraph::Core
