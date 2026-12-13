#include "GraphRefactor.h"

#include <QRectF>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace LogicGraph::Core
{

namespace
{

const PinDescriptor *findResolvedPin(
	const std::vector<PinDescriptor> &pins,
	const QString &pinId,
	PinDirection dir)
{
	for (const PinDescriptor &p : pins)
	{
		if (p.direction == dir && p.id == pinId)
			return &p;
	}
	return nullptr;
}

bool isLoopDescriptor(const QString &descriptorId)
{
	return descriptorId == QStringLiteral("core.flow.for_loop") ||
		descriptorId == QStringLiteral("core.flow.while_loop") ||
		descriptorId == QStringLiteral("core.array.for_each");
}

bool isReservedIdentifier(const QString &ident)
{
	static const QSet<QString> kReserved = {
		QStringLiteral("abstract"), QStringLiteral("as"), QStringLiteral("base"), QStringLiteral("bool"),
		QStringLiteral("break"), QStringLiteral("byte"), QStringLiteral("case"), QStringLiteral("catch"),
		QStringLiteral("char"), QStringLiteral("checked"), QStringLiteral("class"), QStringLiteral("const"),
		QStringLiteral("continue"), QStringLiteral("decimal"), QStringLiteral("default"), QStringLiteral("delegate"),
		QStringLiteral("do"), QStringLiteral("double"), QStringLiteral("else"), QStringLiteral("enum"),
		QStringLiteral("event"), QStringLiteral("explicit"), QStringLiteral("extern"), QStringLiteral("false"),
		QStringLiteral("finally"), QStringLiteral("fixed"), QStringLiteral("float"), QStringLiteral("for"),
		QStringLiteral("foreach"), QStringLiteral("goto"), QStringLiteral("if"), QStringLiteral("implicit"),
		QStringLiteral("in"), QStringLiteral("int"), QStringLiteral("interface"), QStringLiteral("internal"),
		QStringLiteral("is"), QStringLiteral("lock"), QStringLiteral("long"), QStringLiteral("namespace"),
		QStringLiteral("new"), QStringLiteral("null"), QStringLiteral("object"), QStringLiteral("operator"),
		QStringLiteral("out"), QStringLiteral("override"), QStringLiteral("params"), QStringLiteral("private"),
		QStringLiteral("protected"), QStringLiteral("public"), QStringLiteral("readonly"), QStringLiteral("ref"),
		QStringLiteral("return"), QStringLiteral("sbyte"), QStringLiteral("sealed"), QStringLiteral("short"),
		QStringLiteral("sizeof"), QStringLiteral("stackalloc"), QStringLiteral("static"), QStringLiteral("string"),
		QStringLiteral("struct"), QStringLiteral("switch"), QStringLiteral("this"), QStringLiteral("throw"),
		QStringLiteral("true"), QStringLiteral("try"), QStringLiteral("typeof"), QStringLiteral("uint"),
		QStringLiteral("ulong"), QStringLiteral("unchecked"), QStringLiteral("unsafe"), QStringLiteral("ushort"),
		QStringLiteral("using"), QStringLiteral("virtual"), QStringLiteral("void"), QStringLiteral("volatile"),
		QStringLiteral("while"), QStringLiteral("node")
	};
	return kReserved.contains(ident);
}

QString sanitizeIdentifier(const QString &raw, const QString &fallback, bool lowerFirst)
{
	static const QRegularExpression kNonWordRe(QStringLiteral("[^A-Za-z0-9_]+"));
	QString s = raw.trimmed();
	s.replace(kNonWordRe, QStringLiteral("_"));
	while (s.contains(QStringLiteral("__")))
		s.replace(QStringLiteral("__"), QStringLiteral("_"));
	while (s.startsWith(QLatin1Char('_')) && s.size() > 1)
		s.remove(0, 1);
	while (s.endsWith(QLatin1Char('_')) && s.size() > 1)
		s.chop(1);

	if (s.isEmpty() || s == QStringLiteral("_"))
		s = fallback;

	if (!s.isEmpty() && s[0].isDigit())
		s.prepend(QLatin1Char('_'));

	if (!s.isEmpty())
		s[0] = lowerFirst ? s[0].toLower() : s[0].toUpper();

	if (isReservedIdentifier(s))
		s += QStringLiteral("Val");

	return s;
}

QString makeUniqueName(const QString &base, QSet<QString> &used)
{
	QString candidate = base;
	int suffix = 1;
	while (used.contains(candidate))
		candidate = QStringLiteral("%1_%2").arg(base).arg(suffix++);
	used.insert(candidate);
	return candidate;
}

bool isGenericPinDisplayName(const QString &name)
{
	const QString t = name.trimmed();
	return t.isEmpty() ||
		t == QStringLiteral("A") ||
		t == QStringLiteral("B") ||
		t == QStringLiteral("Value") ||
		t == QStringLiteral("In") ||
		t == QStringLiteral("Out") ||
		t == QStringLiteral("Result");
}

struct WireTarget
{
	quint64 nodeId = 0;
	QString pinId;
	QString pinDisplayName;
	QString typeId;
	double nodeY = 0.0;
};

struct BoundaryDataGroup
{
	quint64 fromNodeId = 0;
	QString fromPinId;
	TypeId typeId;
	QString suggestedName;
	double sortY = 0.0;
	std::vector<WireTarget> targets;
};

QSet<QString> collectUsedDocumentSymbolNames(const BlueprintDocument &doc, const NodeCatalog &catalog)
{
	QSet<QString> used;
	for (const FunctionGraph &g : doc.graphs)
	{
		if (!g.name.isEmpty())
			used.insert(g.name);
		if (g.isEventGraph)
		{
			for (const NodeInstance &n : g.nodes)
			{
				const NodeDescriptor *desc = catalog.findNode(n.descriptorId);
				if (!desc || !desc->isEntryPoint)
					continue;
				const QString methodName = n.properties.value(QStringLiteral("methodName")).toString(
					desc->defaultProperties.value(QStringLiteral("methodName")).toString());
				if (!methodName.isEmpty())
					used.insert(methodName);
			}
		}
	}
	for (const VariableDecl &v : doc.variables)
	{
		if (!v.name.isEmpty())
			used.insert(v.name);
	}
	for (const EventDispatcherDecl &d : doc.eventDispatchers)
	{
		if (!d.name.isEmpty())
			used.insert(d.name);
	}
	return used;
}

} // namespace

CollapseResult collapseSelectionToFunction(
	BlueprintDocument &doc,
	const QString &sourceGraphId,
	const std::vector<quint64> &selectedNodeIds,
	const std::vector<quint64> &selectedCommentIds,
	const QString &functionBaseName,
	const TypeRegistry &types,
	const NodeCatalog &catalog)
{
	CollapseResult result;

	// Copy by value: callers often pass graph.id directly, which is invalidated if doc.graphs reallocates.
	const QString targetGraphId = sourceGraphId;
	const FunctionGraph *srcConst = doc.findGraph(targetGraphId);
	if (!srcConst)
	{
		result.error = QStringLiteral("Source graph '%1' could not be found.").arg(targetGraphId);
		return result;
	}

	std::unordered_set<quint64> selectedSet;
	selectedSet.reserve(selectedNodeIds.size());
	for (quint64 nid : selectedNodeIds)
	{
		if (srcConst->findNode(nid) != nullptr)
			selectedSet.insert(nid);
	}

	if (selectedSet.empty())
	{
		result.error = QStringLiteral("Select at least one node to collapse.");
		return result;
	}

	// Validate selected nodes and pre-resolve pin layouts
	struct NodeInfo
	{
		const NodeInstance *node = nullptr;
		const NodeDescriptor *desc = nullptr;
		std::vector<PinDescriptor> pins;
	};
	std::unordered_map<quint64, NodeInfo> resolvedCache;
	auto getInfo = [&](quint64 nodeId) -> const NodeInfo * {
		const auto it = resolvedCache.find(nodeId);
		if (it != resolvedCache.end())
			return &it->second;
		const NodeInstance *ni = srcConst->findNode(nodeId);
		if (!ni)
			return nullptr;
		NodeInfo info;
		info.node = ni;
		info.desc = catalog.findNode(ni->descriptorId);
		info.pins = doc.resolveNodePins(*ni, catalog, srcConst);
		auto [inserted, _] = resolvedCache.emplace(nodeId, std::move(info));
		return &inserted->second;
	};

	bool hasAnyImpureNode = false;
	bool hasBreakLoop = false;
	bool hasLoopNode = false;

	for (quint64 nid : selectedSet)
	{
		const NodeInfo *info = getInfo(nid);
		if (!info || !info->node || !info->desc)
		{
			result.error = QStringLiteral("Selection contains an unknown node descriptor (#%1).").arg(nid);
			return result;
		}
		const QString &did = info->node->descriptorId;
		if (did == QStringLiteral("core.func.entry") ||
			did == QStringLiteral("core.func.return") ||
			did == QStringLiteral("core.flow.return") ||
			info->desc->isEntryPoint)
		{
			result.error = QStringLiteral("Cannot collapse entry or return node '%1' into a function.")
				.arg(info->desc->title);
			return result;
		}
		if (did == QStringLiteral("core.flow.break_loop"))
			hasBreakLoop = true;
		if (isLoopDescriptor(did))
			hasLoopNode = true;

		for (const PinDescriptor &p : info->pins)
		{
			if (p.kind == PinKind::Exec)
			{
				hasAnyImpureNode = true;
				break;
			}
		}
	}

	if (hasBreakLoop && !hasLoopNode)
	{
		result.error = QStringLiteral("Cannot collapse 'Break Loop' without its enclosing loop node.");
		return result;
	}

	// Classify all wires touching or inside the selection
	std::vector<const Wire *> internalWires;
	std::vector<const Wire *> inExecWires;
	std::vector<const Wire *> outExecWires;
	std::vector<const Wire *> inDataWires;
	std::vector<const Wire *> outDataWires;

	for (const Wire &w : srcConst->wires)
	{
		const bool fromIn = (selectedSet.count(w.fromNodeId) > 0);
		const bool toIn = (selectedSet.count(w.toNodeId) > 0);
		if (!fromIn && !toIn)
			continue;

		if (fromIn && toIn)
		{
			internalWires.push_back(&w);
			continue;
		}

		const NodeInfo *fromInfo = getInfo(w.fromNodeId);
		const NodeInfo *toInfo = getInfo(w.toNodeId);
		if (!fromInfo || !toInfo)
			continue;

		const PinDescriptor *fromPin = findResolvedPin(fromInfo->pins, w.fromPinId, PinDirection::Out);
		const PinDescriptor *toPin = findResolvedPin(toInfo->pins, w.toPinId, PinDirection::In);
		if (!fromPin || !toPin)
			continue;

		if (fromIn)
		{
			if (fromPin->kind == PinKind::Exec)
				outExecWires.push_back(&w);
			else
				outDataWires.push_back(&w);
		}
		else
		{
			if (toPin->kind == PinKind::Exec)
				inExecWires.push_back(&w);
			else
				inDataWires.push_back(&w);
		}
	}

	// Group & deduplicate incoming data wires by external (fromNodeId, fromPinId)
	std::map<std::pair<quint64, QString>, BoundaryDataGroup> inGroupMap;
	for (const Wire *w : inDataWires)
	{
		const NodeInfo *fromInfo = getInfo(w->fromNodeId);
		const NodeInfo *toInfo = getInfo(w->toNodeId);
		const PinDescriptor *fromPin = findResolvedPin(fromInfo->pins, w->fromPinId, PinDirection::Out);
		const PinDescriptor *toPin = findResolvedPin(toInfo->pins, w->toPinId, PinDirection::In);
		const auto key = std::make_pair(w->fromNodeId, w->fromPinId);
		BoundaryDataGroup &grp = inGroupMap[key];
		if (grp.fromNodeId == 0)
		{
			grp.fromNodeId = w->fromNodeId;
			grp.fromPinId = w->fromPinId;
			grp.typeId = fromPin->typeId;
			grp.sortY = std::numeric_limits<double>::max();
		}
		if (types.isWildcardType(grp.typeId) && !types.isWildcardType(toPin->typeId))
			grp.typeId = toPin->typeId;
		grp.sortY = std::min(grp.sortY, toInfo->node->position.y());
		grp.targets.push_back(WireTarget{
			w->toNodeId,
			w->toPinId,
			toPin->displayName,
			toPin->typeId,
			toInfo->node->position.y()
		});
	}

	std::vector<BoundaryDataGroup> inDataGroups;
	inDataGroups.reserve(inGroupMap.size());
	for (auto &[_, grp] : inGroupMap)
	{
		const NodeInfo *fromInfo = getInfo(grp.fromNodeId);
		const PinDescriptor *fromPin = findResolvedPin(fromInfo->pins, grp.fromPinId, PinDirection::Out);
		QString baseName;
		if (fromInfo->node->descriptorId == QStringLiteral("core.var.get"))
		{
			const QString varRef = fromInfo->node->properties.value(QStringLiteral("variableId")).toString();
			if (const VariableDecl *v = doc.findVariable(varRef))
				baseName = v->name;
		}
		if (baseName.isEmpty() && grp.targets.size() == 1 && !isGenericPinDisplayName(grp.targets.front().pinDisplayName))
			baseName = grp.targets.front().pinDisplayName;
		if (baseName.isEmpty() && fromPin && !isGenericPinDisplayName(fromPin->displayName))
			baseName = fromPin->displayName;
		if (baseName.isEmpty() && grp.targets.size() == 1 && !grp.targets.front().pinDisplayName.trimmed().isEmpty())
			baseName = grp.targets.front().pinDisplayName;
		if (baseName.isEmpty() && fromPin && !fromPin->displayName.trimmed().isEmpty())
			baseName = fromPin->displayName;
		if (baseName.isEmpty())
			baseName = QStringLiteral("inParam");
		grp.suggestedName = baseName;
		inDataGroups.push_back(std::move(grp));
	}
	std::sort(inDataGroups.begin(), inDataGroups.end(), [](const BoundaryDataGroup &a, const BoundaryDataGroup &b) {
		if (a.sortY != b.sortY)
			return a.sortY < b.sortY;
		if (a.fromNodeId != b.fromNodeId)
			return a.fromNodeId < b.fromNodeId;
		return a.fromPinId < b.fromPinId;
	});

	// Group & deduplicate outgoing data wires by internal (fromNodeId, fromPinId)
	std::map<std::pair<quint64, QString>, BoundaryDataGroup> outGroupMap;
	for (const Wire *w : outDataWires)
	{
		const NodeInfo *fromInfo = getInfo(w->fromNodeId);
		const NodeInfo *toInfo = getInfo(w->toNodeId);
		const PinDescriptor *fromPin = findResolvedPin(fromInfo->pins, w->fromPinId, PinDirection::Out);
		const PinDescriptor *toPin = findResolvedPin(toInfo->pins, w->toPinId, PinDirection::In);
		const auto key = std::make_pair(w->fromNodeId, w->fromPinId);
		BoundaryDataGroup &grp = outGroupMap[key];
		if (grp.fromNodeId == 0)
		{
			grp.fromNodeId = w->fromNodeId;
			grp.fromPinId = w->fromPinId;
			grp.typeId = fromPin->typeId;
			grp.sortY = fromInfo->node->position.y();
		}
		if (types.isWildcardType(grp.typeId) && !types.isWildcardType(toPin->typeId))
			grp.typeId = toPin->typeId;
		grp.targets.push_back(WireTarget{
			w->toNodeId,
			w->toPinId,
			toPin->displayName,
			toPin->typeId,
			toInfo->node->position.y()
		});
	}

	std::vector<BoundaryDataGroup> outDataGroups;
	outDataGroups.reserve(outGroupMap.size());
	for (auto &[_, grp] : outGroupMap)
	{
		const NodeInfo *fromInfo = getInfo(grp.fromNodeId);
		const PinDescriptor *fromPin = findResolvedPin(fromInfo->pins, grp.fromPinId, PinDirection::Out);
		QString baseName;
		if (fromPin && !isGenericPinDisplayName(fromPin->displayName))
			baseName = fromPin->displayName;
		if (baseName.isEmpty() && grp.targets.size() == 1 && !isGenericPinDisplayName(grp.targets.front().pinDisplayName))
			baseName = grp.targets.front().pinDisplayName;
		if (baseName.isEmpty() && grp.targets.size() == 1 && !grp.targets.front().pinDisplayName.trimmed().isEmpty())
			baseName = grp.targets.front().pinDisplayName;
		if (baseName.isEmpty())
			baseName = QStringLiteral("result");
		grp.suggestedName = baseName;
		outDataGroups.push_back(std::move(grp));
	}
	std::sort(outDataGroups.begin(), outDataGroups.end(), [](const BoundaryDataGroup &a, const BoundaryDataGroup &b) {
		if (a.sortY != b.sortY)
			return a.sortY < b.sortY;
		if (a.fromNodeId != b.fromNodeId)
			return a.fromNodeId < b.fromNodeId;
		return a.fromPinId < b.fromPinId;
	});

	// Determine pure vs impure mode and validate execution boundaries
	bool isPure = false;
	std::pair<quint64, QString> entryExecTarget{0, {}};
	bool hasOutsideExecTarget = false;
	std::pair<quint64, QString> outsideExecTarget{0, {}};
	std::vector<std::pair<quint64, QString>> returnExecSources;

	if (!hasAnyImpureNode && inExecWires.empty() && outExecWires.empty())
	{
		if (outDataGroups.empty())
		{
			result.error = QStringLiteral(
				"Pure selection has no outgoing data output to return. Connect an output pin or include execution nodes.");
			return result;
		}
		if (outDataGroups.size() > 1)
		{
			result.error = QStringLiteral(
				"Pure functions currently support exactly 1 output value (selection has %1 outputs). Select a single output or include execution flow.")
				.arg(outDataGroups.size());
			return result;
		}
		isPure = true;
	}
	else
	{
		isPure = false;

		// Incoming execution target
		std::map<std::pair<quint64, QString>, int> distinctInTargets;
		for (const Wire *w : inExecWires)
			distinctInTargets[{w->toNodeId, w->toPinId}]++;

		if (distinctInTargets.size() > 1)
		{
			result.error = QStringLiteral(
				"Cannot collapse selection with multiple execution entry targets (%1 distinct entry pins).")
				.arg(distinctInTargets.size());
			return result;
		}
		if (distinctInTargets.size() == 1)
		{
			entryExecTarget = distinctInTargets.begin()->first;
		}
		else
		{
			std::vector<std::pair<quint64, QString>> candidates;
			for (quint64 nid : selectedSet)
			{
				const NodeInfo *info = getInfo(nid);
				QString firstExecIn;
				for (const PinDescriptor &p : info->pins)
				{
					if (p.direction == PinDirection::In && p.kind == PinKind::Exec)
					{
						firstExecIn = p.id;
						break;
					}
				}
				if (firstExecIn.isEmpty())
					continue;
				const bool hasInternalIncoming = std::any_of(internalWires.begin(), internalWires.end(), [&](const Wire *w) {
					return w->toNodeId == nid && w->toPinId == firstExecIn;
				});
				if (!hasInternalIncoming)
					candidates.emplace_back(nid, firstExecIn);
			}

			if (candidates.size() > 1)
			{
				result.error = QStringLiteral("Selection contains multiple disconnected execution chains. Select a single connected flow.");
				return result;
			}
			if (candidates.empty())
			{
				result.error = QStringLiteral("Impure selection has no execution entry point.");
				return result;
			}
			entryExecTarget = candidates.front();
		}

		// Outgoing execution targets
		std::map<std::pair<quint64, QString>, int> distinctOutTargets;
		for (const Wire *w : outExecWires)
			distinctOutTargets[{w->toNodeId, w->toPinId}]++;

		if (distinctOutTargets.size() > 1)
		{
			result.error = QStringLiteral(
				"Cannot collapse selection with multiple divergent external execution targets (%1 distinct targets).")
				.arg(distinctOutTargets.size());
			return result;
		}
		if (distinctOutTargets.size() == 1)
		{
			hasOutsideExecTarget = true;
			outsideExecTarget = distinctOutTargets.begin()->first;

			std::set<std::pair<quint64, QString>> seenSources;
			for (const Wire *w : outExecWires)
			{
				const auto srcKey = std::make_pair(w->fromNodeId, w->fromPinId);
				if (seenSources.insert(srcKey).second)
					returnExecSources.push_back(srcKey);
			}
		}
		else
		{
			std::vector<std::pair<quint64, QString>> terminalExecOuts;
			for (quint64 nid : selectedSet)
			{
				const NodeInfo *info = getInfo(nid);
				QString lastSeqPin;
				if (info->node->descriptorId == QStringLiteral("core.flow.sequence"))
				{
					const int pinCount = std::clamp(info->node->properties.value(QStringLiteral("pinCount")).toInt(2), 2, 32);
					lastSeqPin = QStringLiteral("then_%1").arg(pinCount - 1);
				}

				for (const PinDescriptor &p : info->pins)
				{
					if (p.direction != PinDirection::Out || p.kind != PinKind::Exec)
						continue;
					if (p.id == QStringLiteral("body") || p.id == QStringLiteral("on_event"))
						continue;
					if (!lastSeqPin.isEmpty() && p.id != lastSeqPin)
						continue;

					const bool hasInternalOut = std::any_of(internalWires.begin(), internalWires.end(), [&](const Wire *w) {
						return w->fromNodeId == nid && w->fromPinId == p.id;
					});
					if (!hasInternalOut)
						terminalExecOuts.emplace_back(nid, p.id);
				}
			}

			if (!outDataGroups.empty())
			{
				if (terminalExecOuts.empty())
				{
					result.error = QStringLiteral(
						"Impure selection produces output values but has no open execution exit to wire to Return.");
					return result;
				}
				returnExecSources = std::move(terminalExecOuts);
			}
			else if (terminalExecOuts.size() == 1)
			{
				returnExecSources = std::move(terminalExecOuts);
			}
		}
	}

	// Compute selection bounding box and identify enclosed/selected comment boxes
	double minX = std::numeric_limits<double>::max();
	double minY = std::numeric_limits<double>::max();
	double maxX = std::numeric_limits<double>::lowest();
	double maxY = std::numeric_limits<double>::lowest();
	for (quint64 nid : selectedSet)
	{
		const QPointF &pos = srcConst->findNode(nid)->position;
		minX = std::min(minX, pos.x());
		minY = std::min(minY, pos.y());
		maxX = std::max(maxX, pos.x());
		maxY = std::max(maxY, pos.y());
	}
	const QPointF center((minX + maxX) * 0.5, (minY + maxY) * 0.5);

	std::unordered_set<quint64> explicitCommentSet(selectedCommentIds.begin(), selectedCommentIds.end());
	std::unordered_set<quint64> movedCommentSet;
	std::vector<CommentBox> movedComments;
	for (const CommentBox &c : srcConst->comments)
	{
		bool shouldMove = (explicitCommentSet.count(c.id) > 0);
		if (!shouldMove)
		{
			const QRectF rect(c.position, c.size);
			bool hasSelectedInside = false;
			bool hasUnselectedInside = false;
			for (const NodeInstance &n : srcConst->nodes)
			{
				if (!rect.contains(n.position))
					continue;
				if (selectedSet.count(n.id) > 0)
					hasSelectedInside = true;
				else
					hasUnselectedInside = true;
			}
			if (hasSelectedInside && !hasUnselectedInside)
				shouldMove = true;
		}
		if (shouldMove)
		{
			movedCommentSet.insert(c.id);
			movedComments.push_back(c);
		}
	}

	// Allocate unique function name and parameter names
	QSet<QString> usedSymbolNames = collectUsedDocumentSymbolNames(doc, catalog);
	const QString cleanFuncBase = sanitizeIdentifier(functionBaseName, QStringLiteral("CollapsedFunction"), false);
	const QString uniqueFuncName = makeUniqueName(cleanFuncBase, usedSymbolNames);

	QSet<QString> usedParamNames;
	std::vector<FunctionParam> funcInputs;
	funcInputs.reserve(inDataGroups.size());
	for (size_t i = 0; i < inDataGroups.size(); ++i)
	{
		const BoundaryDataGroup &grp = inDataGroups[i];
		FunctionParam p;
		p.id = QStringLiteral("p_in_%1").arg(i);
		p.name = makeUniqueName(sanitizeIdentifier(grp.suggestedName, QStringLiteral("inParam"), true), usedParamNames);
		p.typeId = grp.typeId;
		funcInputs.push_back(std::move(p));
	}

	std::vector<FunctionParam> funcOutputs;
	funcOutputs.reserve(outDataGroups.size());
	for (size_t i = 0; i < outDataGroups.size(); ++i)
	{
		const BoundaryDataGroup &grp = outDataGroups[i];
		FunctionParam p;
		p.id = QStringLiteral("p_out_%1").arg(i);
		p.name = makeUniqueName(sanitizeIdentifier(grp.suggestedName, QStringLiteral("result"), true), usedParamNames);
		p.typeId = grp.typeId;
		funcOutputs.push_back(std::move(p));
	}

	// Build the new FunctionGraph
	FunctionGraph newFunc;
	newFunc.id = QStringLiteral("func_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
	while (doc.findGraph(newFunc.id) != nullptr)
		newFunc.id = QStringLiteral("func_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
	newFunc.name = uniqueFuncName;
	newFunc.isEventGraph = false;
	newFunc.isPure = isPure;
	newFunc.accessModifier = QStringLiteral("private");
	newFunc.inputs = funcInputs;
	newFunc.outputs = funcOutputs;

	const quint64 entryId = newFunc.addNode(QStringLiteral("core.func.entry"), QPointF(minX - center.x() - 280.0, 0.0));
	const quint64 returnId = newFunc.addNode(QStringLiteral("core.func.return"), QPointF(maxX - center.x() + 280.0, 0.0));

	std::unordered_map<quint64, quint64> oldToNewNodeId;
	oldToNewNodeId.reserve(selectedSet.size());
	for (const NodeInstance &n : srcConst->nodes)
	{
		if (selectedSet.count(n.id) == 0)
			continue;
		const quint64 clonedId = newFunc.addNode(n.descriptorId, n.position - center, n.properties);
		if (NodeInstance *cloned = newFunc.findNode(clonedId))
			cloned->pinDefaultValues = n.pinDefaultValues;
		oldToNewNodeId[n.id] = clonedId;
	}

	for (CommentBox c : movedComments)
	{
		c.id = newFunc.allocateId();
		c.position -= center;
		newFunc.comments.push_back(std::move(c));
	}

	for (const Wire *w : internalWires)
		newFunc.addWire(oldToNewNodeId.at(w->fromNodeId), w->fromPinId, oldToNewNodeId.at(w->toNodeId), w->toPinId);

	if (!isPure)
		newFunc.addWire(entryId, QStringLiteral("exec"), oldToNewNodeId.at(entryExecTarget.first), entryExecTarget.second);

	for (size_t i = 0; i < inDataGroups.size(); ++i)
	{
		for (const WireTarget &t : inDataGroups[i].targets)
			newFunc.addWire(entryId, funcInputs[i].id, oldToNewNodeId.at(t.nodeId), t.pinId);
	}

	for (size_t i = 0; i < outDataGroups.size(); ++i)
	{
		newFunc.addWire(
			oldToNewNodeId.at(outDataGroups[i].fromNodeId),
			outDataGroups[i].fromPinId,
			returnId,
			funcOutputs[i].id);
	}

	if (!isPure)
	{
		for (const auto &[fromNodeId, fromPinId] : returnExecSources)
			newFunc.addWire(oldToNewNodeId.at(fromNodeId), fromPinId, returnId, QStringLiteral("exec"));
	}

	// Copy external wires by value before mutating doc (srcConst becomes invalid after doc.graphs.push_back)
	struct PendingExecInWire
	{
		quint64 fromNodeId = 0;
		QString fromPinId;
	};
	std::vector<PendingExecInWire> pendingExecIns;
	pendingExecIns.reserve(inExecWires.size());
	for (const Wire *w : inExecWires)
		pendingExecIns.push_back(PendingExecInWire{w->fromNodeId, w->fromPinId});

	const QString newGraphId = newFunc.id;
	const QString newGraphName = newFunc.name;
	doc.graphs.push_back(std::move(newFunc));

	// Re-acquire mutable pointer after vector reallocation
	FunctionGraph *src = doc.findGraph(targetGraphId);
	if (!src)
	{
		result.error = QStringLiteral("Source graph '%1' disappeared after refactoring.").arg(targetGraphId);
		return result;
	}
	const quint64 callNodeId = src->addNode(
		QStringLiteral("core.func.call"),
		center,
		QJsonObject{{QStringLiteral("graphId"), newGraphId}});

	src->wires.erase(
		std::remove_if(src->wires.begin(), src->wires.end(), [&](const Wire &w) {
			return selectedSet.count(w.fromNodeId) > 0 || selectedSet.count(w.toNodeId) > 0;
		}),
		src->wires.end());

	src->nodes.erase(
		std::remove_if(src->nodes.begin(), src->nodes.end(), [&](const NodeInstance &n) {
			return selectedSet.count(n.id) > 0;
		}),
		src->nodes.end());

	if (!movedCommentSet.empty())
	{
		src->comments.erase(
			std::remove_if(src->comments.begin(), src->comments.end(), [&](const CommentBox &c) {
				return movedCommentSet.count(c.id) > 0;
			}),
			src->comments.end());
	}

	if (!isPure)
	{
		for (const PendingExecInWire &inW : pendingExecIns)
			src->addWire(inW.fromNodeId, inW.fromPinId, callNodeId, QStringLiteral("exec"));

		if (hasOutsideExecTarget)
			src->addWire(callNodeId, QStringLiteral("exec"), outsideExecTarget.first, outsideExecTarget.second);
	}

	for (size_t i = 0; i < inDataGroups.size(); ++i)
		src->addWire(inDataGroups[i].fromNodeId, inDataGroups[i].fromPinId, callNodeId, funcInputs[i].id);

	for (size_t i = 0; i < outDataGroups.size(); ++i)
	{
		for (const WireTarget &t : outDataGroups[i].targets)
			src->addWire(callNodeId, funcOutputs[i].id, t.nodeId, t.pinId);
	}

	result.ok = true;
	result.newGraphId = newGraphId;
	result.newGraphName = newGraphName;
	result.callNodeId = callNodeId;
	result.isPure = isPure;
	result.inputCount = static_cast<int>(funcInputs.size());
	result.outputCount = static_cast<int>(funcOutputs.size());
	return result;
}

} // namespace LogicGraph::Core
