#include "BlueprintSearch.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QStringList>

namespace LogicGraph::Core
{

namespace
{

QString formatSearchableJsonValue(const QJsonValue &val)
{
	if (val.isUndefined() || val.isNull())
		return {};
	if (val.isString())
		return val.toString();
	if (val.isBool())
		return val.toBool() ? QStringLiteral("true") : QStringLiteral("false");
	if (val.isDouble())
		return QString::number(val.toDouble(), 'g', 6);
	if (val.isArray())
	{
		QStringList parts;
		const QJsonArray arr = val.toArray();
		parts.reserve(arr.size());
		for (const QJsonValue &elem : arr)
		{
			const QString s = formatSearchableJsonValue(elem);
			if (!s.isEmpty())
				parts.append(s);
		}
		return parts.join(QStringLiteral(", "));
	}
	return {};
}

QString topLevelCategory(const QString &catPath)
{
	const int slash = catPath.indexOf(QLatin1Char('/'));
	const QString top = (slash >= 0) ? catPath.left(slash).trimmed() : catPath.trimmed();
	return top.isEmpty() ? QStringLiteral("Node") : top;
}

QString classifyNodeCategory(const NodeInstance &node, const NodeDescriptor *desc)
{
	if (node.descriptorId == QStringLiteral("core.var.get") ||
		node.descriptorId == QStringLiteral("core.var.set"))
	{
		return QStringLiteral("Variable");
	}
	if (node.descriptorId == QStringLiteral("core.func.call") ||
		node.descriptorId == QStringLiteral("core.func.entry") ||
		node.descriptorId == QStringLiteral("core.func.return"))
	{
		return QStringLiteral("Function");
	}
	if (node.descriptorId.startsWith(QStringLiteral("core.event.")))
		return QStringLiteral("Event");
	return desc ? topLevelCategory(desc->category) : QStringLiteral("Node");
}

bool containsAllTokens(const QStringList &haystacks, const QStringList &tokens)
{
	for (const QString &token : tokens)
	{
		bool found = false;
		for (const QString &h : haystacks)
		{
			if (h.contains(token, Qt::CaseInsensitive))
			{
				found = true;
				break;
			}
		}
		if (!found)
			return false;
	}
	return true;
}

const PinDescriptor *findResolvedInputPin(const std::vector<PinDescriptor> &pins, const QString &pinId)
{
	for (const PinDescriptor &p : pins)
	{
		if (p.direction == PinDirection::In && p.id == pinId)
			return &p;
	}
	return nullptr;
}

} // namespace

QString resolveNodeDisplayTitle(
	const BlueprintDocument &doc,
	const FunctionGraph &graph,
	const NodeInstance &node,
	const TypeRegistry &types,
	const NodeCatalog &catalog)
{
	if (node.descriptorId == QStringLiteral("core.func.entry"))
		return graph.name;

	if (node.descriptorId == QStringLiteral("core.func.return"))
		return QStringLiteral("Return");

	if (node.descriptorId == QStringLiteral("core.func.call"))
	{
		const QString ref = node.properties.value(QStringLiteral("graphId")).toString();
		if (const FunctionGraph *target = doc.findGraph(ref); target && !target->isEventGraph)
			return target->isPure ? (target->name + QStringLiteral(" (Pure)")) : target->name;
		return QStringLiteral("Call <Missing>");
	}

	if (node.descriptorId == QStringLiteral("core.var.get") ||
		node.descriptorId == QStringLiteral("core.var.set"))
	{
		const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
		const VariableDecl *v = doc.findVariable(varRef);
		const QString prefix = (node.descriptorId == QStringLiteral("core.var.get"))
			? QStringLiteral("Get ")
			: QStringLiteral("Set ");
		return v ? (prefix + v->name) : (prefix + QStringLiteral("<Unbound>"));
	}

	if (node.descriptorId == QStringLiteral("core.event.custom"))
	{
		const QString m = node.properties.value(QStringLiteral("methodName")).toString();
		if (!m.isEmpty())
			return QStringLiteral("Event ") + m;
	}

	if (node.descriptorId == QStringLiteral("core.event.call_dispatcher") ||
		node.descriptorId == QStringLiteral("core.event.bind_dispatcher"))
	{
		const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
		const EventDispatcherDecl *disp = doc.findEventDispatcher(dispRef);
		const QString prefix = (node.descriptorId == QStringLiteral("core.event.call_dispatcher"))
			? QStringLiteral("Call ")
			: QStringLiteral("Bind ");
		return disp ? (prefix + disp->name) : (prefix + QStringLiteral("<Unbound>"));
	}

	if (node.descriptorId == QStringLiteral("core.flow.switch_enum"))
	{
		const QString enumTypeId = node.properties.value(QStringLiteral("enumTypeId")).toString();
		if (const TypeDescriptor *td = types.findType(enumTypeId))
			return QStringLiteral("Switch on %1").arg(td->displayName);
		return QStringLiteral("Switch on Enum");
	}

	if (node.descriptorId == QStringLiteral("core.flow.cast"))
	{
		const QString targetTypeId = node.properties.value(QStringLiteral("targetTypeId")).toString().trimmed();
		if (const TypeDescriptor *td = types.findType(targetTypeId))
			return QStringLiteral("Cast To %1").arg(td->displayName);
		return QStringLiteral("Cast To <Select Type>");
	}

	if (node.descriptorId == QStringLiteral("core.array.make"))
	{
		const QString elemTypeId = node.properties.value(QStringLiteral("elementTypeId")).toString().trimmed();
		if (!elemTypeId.isEmpty() && !types.isWildcardType(elemTypeId))
		{
			if (const TypeDescriptor *td = types.findType(elemTypeId))
				return QStringLiteral("Make %1 Array").arg(td->displayName);
		}
	}

	if (node.descriptorId == QStringLiteral("core.logic.compare_float"))
	{
		const QString op = node.properties.value(QStringLiteral("op")).toString(QStringLiteral(">"));
		return QStringLiteral("Float %1 Float").arg(op);
	}
	if (node.descriptorId == QStringLiteral("core.logic.compare_int"))
	{
		const QString op = node.properties.value(QStringLiteral("op")).toString(QStringLiteral("=="));
		return QStringLiteral("Int %1 Int").arg(op);
	}

	const NodeDescriptor *desc = catalog.findNode(node.descriptorId);
	return desc ? desc->title : node.descriptorId;
}

std::vector<SearchMatch> searchBlueprint(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &query)
{
	std::vector<SearchMatch> results;
	const QString trimmed = query.trimmed();
	if (trimmed.isEmpty())
		return results;

	static const QRegularExpression kWhitespaceRe(QStringLiteral("\\s+"));
	const QStringList tokens = trimmed.split(kWhitespaceRe, Qt::SkipEmptyParts);
	if (tokens.isEmpty())
		return results;

	for (const FunctionGraph &graph : doc.graphs)
	{
		for (const NodeInstance &node : graph.nodes)
		{
			const NodeDescriptor *desc = catalog.findNode(node.descriptorId);
			const QString title = resolveNodeDisplayTitle(doc, graph, node, types, catalog);

			QStringList haystacks;
			haystacks << title << node.descriptorId;
			if (desc)
			{
				if (!desc->title.isEmpty())
					haystacks << desc->title;
				if (!desc->category.isEmpty())
					haystacks << desc->category;
			}

			QString baseDetail = desc && !desc->category.isEmpty() ? desc->category : node.descriptorId;

			if (node.descriptorId == QStringLiteral("core.var.get") ||
				node.descriptorId == QStringLiteral("core.var.set"))
			{
				const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
				if (const VariableDecl *v = doc.findVariable(varRef))
					haystacks << v->name;
				baseDetail = (node.descriptorId == QStringLiteral("core.var.get"))
					? QStringLiteral("Read (Get)")
					: QStringLiteral("Write (Set)");
			}
			else if (node.descriptorId == QStringLiteral("core.func.call"))
			{
				const QString targetRef = node.properties.value(QStringLiteral("graphId")).toString();
				if (const FunctionGraph *fg = doc.findGraph(targetRef); fg && !fg->isEventGraph)
				{
					haystacks << fg->name;
					baseDetail = fg->isPure ? QStringLiteral("Call Pure Function") : QStringLiteral("Call Function");
				}
				else
				{
					baseDetail = QStringLiteral("Call Function");
				}
			}
			else if (node.descriptorId == QStringLiteral("core.event.call_dispatcher") ||
				node.descriptorId == QStringLiteral("core.event.bind_dispatcher"))
			{
				const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
				if (const EventDispatcherDecl *disp = doc.findEventDispatcher(dispRef))
					haystacks << disp->name;
				baseDetail = (node.descriptorId == QStringLiteral("core.event.call_dispatcher"))
					? QStringLiteral("Call Dispatcher")
					: QStringLiteral("Bind Dispatcher");
			}
			else if (node.descriptorId == QStringLiteral("core.event.custom"))
			{
				const QString methodName = node.properties.value(QStringLiteral("methodName")).toString();
				if (!methodName.isEmpty())
					haystacks << methodName;
			}
			else if (node.descriptorId == QStringLiteral("core.func.entry"))
			{
				haystacks << graph.name;
			}

			const QString op = node.properties.value(QStringLiteral("op")).toString();
			if (!op.isEmpty())
				haystacks << op;

			auto addTypeSearchTerms = [&](const QString &typeId) {
				if (typeId.isEmpty())
					return;
				haystacks << typeId;
				const QString dispName = types.displayNameForType(typeId);
				if (!dispName.isEmpty())
					haystacks << dispName;
			};
			addTypeSearchTerms(node.properties.value(QStringLiteral("enumTypeId")).toString());
			addTypeSearchTerms(node.properties.value(QStringLiteral("targetTypeId")).toString());
			addTypeSearchTerms(node.properties.value(QStringLiteral("elementTypeId")).toString());

			const QJsonArray casesArr = node.properties.value(QStringLiteral("cases")).toArray();
			for (const QJsonValue &caseVal : casesArr)
			{
				const QString cs = formatSearchableJsonValue(caseVal);
				if (!cs.isEmpty())
					haystacks << cs;
			}

			QString matchedPinDetail;
			if (!node.pinDefaultValues.isEmpty())
			{
				const auto pins = doc.resolveNodePins(node, catalog, &graph);
				for (auto it = node.pinDefaultValues.cbegin(); it != node.pinDefaultValues.cend(); ++it)
				{
					const PinDescriptor *pin = findResolvedInputPin(pins, it.key());
					const QString pinLabel = (pin && !pin->displayName.isEmpty()) ? pin->displayName : it.key();
					const QString valStr = formatSearchableJsonValue(it.value());
					if (!pinLabel.isEmpty())
						haystacks << pinLabel;
					if (!valStr.isEmpty())
						haystacks << valStr;

					if (matchedPinDetail.isEmpty() && !valStr.isEmpty())
					{
						for (const QString &token : tokens)
						{
							if (valStr.contains(token, Qt::CaseInsensitive) ||
								pinLabel.contains(token, Qt::CaseInsensitive))
							{
								matchedPinDetail = QStringLiteral("Pin '%1' = %2").arg(pinLabel, valStr);
								break;
							}
						}
					}
				}
			}

			if (!containsAllTokens(haystacks, tokens))
				continue;

			results.push_back(SearchMatch{
				graph.id,
				graph.name,
				SearchTargetKind::Node,
				node.id,
				title,
				matchedPinDetail.isEmpty() ? baseDetail : matchedPinDetail,
				classifyNodeCategory(node, desc)
			});
		}

		for (const CommentBox &comment : graph.comments)
		{
			const QStringList haystacks{comment.title, QStringLiteral("comment")};
			if (!containsAllTokens(haystacks, tokens))
				continue;

			results.push_back(SearchMatch{
				graph.id,
				graph.name,
				SearchTargetKind::Comment,
				comment.id,
				comment.title,
				QStringLiteral("Comment Box"),
				QStringLiteral("Comment")
			});
		}
	}

	return results;
}

std::vector<SearchMatch> findVariableReferences(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &variableId)
{
	std::vector<SearchMatch> results;
	if (variableId.trimmed().isEmpty())
		return results;

	const VariableDecl *target = doc.findVariable(variableId);
	for (const FunctionGraph &graph : doc.graphs)
	{
		for (const NodeInstance &node : graph.nodes)
		{
			const bool isGet = (node.descriptorId == QStringLiteral("core.var.get"));
			const bool isSet = (node.descriptorId == QStringLiteral("core.var.set"));
			if (!isGet && !isSet)
				continue;

			const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
			const bool matches = target
				? (doc.findVariable(varRef) == target)
				: (varRef == variableId);
			if (!matches)
				continue;

			results.push_back(SearchMatch{
				graph.id,
				graph.name,
				SearchTargetKind::Node,
				node.id,
				resolveNodeDisplayTitle(doc, graph, node, types, catalog),
				isGet ? QStringLiteral("Read (Get)") : QStringLiteral("Write (Set)"),
				QStringLiteral("Variable")
			});
		}
	}
	return results;
}

std::vector<SearchMatch> findFunctionReferences(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &graphId)
{
	std::vector<SearchMatch> results;
	const FunctionGraph *target = doc.findGraph(graphId);
	if (!target || target->isEventGraph)
		return results;

	for (const FunctionGraph &graph : doc.graphs)
	{
		for (const NodeInstance &node : graph.nodes)
		{
			if (node.descriptorId != QStringLiteral("core.func.call"))
				continue;

			const QString targetRef = node.properties.value(QStringLiteral("graphId")).toString();
			if (doc.findGraph(targetRef) != target)
				continue;

			results.push_back(SearchMatch{
				graph.id,
				graph.name,
				SearchTargetKind::Node,
				node.id,
				resolveNodeDisplayTitle(doc, graph, node, types, catalog),
				target->isPure ? QStringLiteral("Call Pure Function") : QStringLiteral("Call Function"),
				QStringLiteral("Function")
			});
		}
	}
	return results;
}

std::vector<SearchMatch> findEventDispatcherReferences(
	const BlueprintDocument &doc,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QString &dispatcherId)
{
	std::vector<SearchMatch> results;
	if (dispatcherId.trimmed().isEmpty())
		return results;

	const EventDispatcherDecl *target = doc.findEventDispatcher(dispatcherId);
	for (const FunctionGraph &graph : doc.graphs)
	{
		for (const NodeInstance &node : graph.nodes)
		{
			const bool isCall = (node.descriptorId == QStringLiteral("core.event.call_dispatcher"));
			const bool isBind = (node.descriptorId == QStringLiteral("core.event.bind_dispatcher"));
			if (!isCall && !isBind)
				continue;

			const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
			const bool matches = target
				? (doc.findEventDispatcher(dispRef) == target)
				: (dispRef == dispatcherId);
			if (!matches)
				continue;

			results.push_back(SearchMatch{
				graph.id,
				graph.name,
				SearchTargetKind::Node,
				node.id,
				resolveNodeDisplayTitle(doc, graph, node, types, catalog),
				isCall ? QStringLiteral("Call Dispatcher") : QStringLiteral("Bind Dispatcher"),
				QStringLiteral("Event")
			});
		}
	}
	return results;
}

} // namespace LogicGraph::Core
