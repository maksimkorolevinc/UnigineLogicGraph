#include "BlueprintGraph.h"

#include <QHash>
#include <QJsonArray>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>
#include <QUuid>

#include <algorithm>
#include <vector>

namespace LogicGraph::Core
{

namespace
{

QJsonObject pointToJson(const QPointF &pt)
{
	QJsonObject obj;
	obj[QStringLiteral("x")] = pt.x();
	obj[QStringLiteral("y")] = pt.y();
	return obj;
}

QPointF pointFromJson(const QJsonObject &obj)
{
	return QPointF(obj.value(QStringLiteral("x")).toDouble(0.0), obj.value(QStringLiteral("y")).toDouble(0.0));
}

QJsonObject sizeToJson(const QSizeF &sz)
{
	QJsonObject obj;
	obj[QStringLiteral("w")] = sz.width();
	obj[QStringLiteral("h")] = sz.height();
	return obj;
}

QSizeF sizeFromJson(const QJsonObject &obj)
{
	return QSizeF(obj.value(QStringLiteral("w")).toDouble(400.0), obj.value(QStringLiteral("h")).toDouble(260.0));
}

QJsonObject variableToJson(const VariableDecl &v)
{
	QJsonObject obj;
	obj[QStringLiteral("id")] = v.id;
	obj[QStringLiteral("name")] = v.name;
	obj[QStringLiteral("typeId")] = v.typeId;
	if (!v.defaultValue.isUndefined() && !v.defaultValue.isNull())
		obj[QStringLiteral("defaultValue")] = v.defaultValue;
	obj[QStringLiteral("showInEditor")] = v.showInEditor;
	if (!v.category.isEmpty())
		obj[QStringLiteral("category")] = v.category;
	if (!v.tooltip.isEmpty())
		obj[QStringLiteral("tooltip")] = v.tooltip;
	return obj;
}

bool variableFromJson(const QJsonObject &obj, VariableDecl &out, QString *errorOut)
{
	out.id = obj.value(QStringLiteral("id")).toString();
	out.name = obj.value(QStringLiteral("name")).toString();
	out.typeId = obj.value(QStringLiteral("typeId")).toString();
	if (out.id.isEmpty() || out.name.isEmpty() || out.typeId.isEmpty())
	{
		if (errorOut)
			*errorOut = QStringLiteral("Variable declaration missing 'id', 'name', or 'typeId'");
		return false;
	}
	out.defaultValue = obj.value(QStringLiteral("defaultValue"));
	out.showInEditor = obj.value(QStringLiteral("showInEditor")).toBool(true);
	out.category = obj.value(QStringLiteral("category")).toString();
	out.tooltip = obj.value(QStringLiteral("tooltip")).toString();
	return true;
}

QJsonObject functionParamToJson(const FunctionParam &p)
{
	QJsonObject obj;
	obj[QStringLiteral("id")] = p.id;
	obj[QStringLiteral("name")] = p.name;
	obj[QStringLiteral("typeId")] = p.typeId;
	if (!p.defaultValue.isUndefined() && !p.defaultValue.isNull())
		obj[QStringLiteral("defaultValue")] = p.defaultValue;
	return obj;
}

bool functionParamFromJson(const QJsonObject &obj, FunctionParam &out, QString *errorOut)
{
	out.id = obj.value(QStringLiteral("id")).toString();
	out.name = obj.value(QStringLiteral("name")).toString();
	out.typeId = obj.value(QStringLiteral("typeId")).toString();
	if (out.id.isEmpty() || out.name.isEmpty() || out.typeId.isEmpty())
	{
		if (errorOut)
			*errorOut = QStringLiteral("Function parameter missing 'id', 'name', or 'typeId'");
		return false;
	}
	out.defaultValue = obj.value(QStringLiteral("defaultValue"));
	return true;
}

QJsonObject eventDispatcherToJson(const EventDispatcherDecl &d)
{
	QJsonObject obj;
	obj[QStringLiteral("id")] = d.id;
	obj[QStringLiteral("name")] = d.name;
	if (!d.params.empty())
	{
		QJsonArray arr;
		for (const FunctionParam &p : d.params)
			arr.append(functionParamToJson(p));
		obj[QStringLiteral("params")] = arr;
	}
	return obj;
}

bool eventDispatcherFromJson(const QJsonObject &obj, EventDispatcherDecl &out, QString *errorOut)
{
	out.id = obj.value(QStringLiteral("id")).toString();
	out.name = obj.value(QStringLiteral("name")).toString();
	if (out.id.isEmpty() || out.name.isEmpty())
	{
		if (errorOut)
			*errorOut = QStringLiteral("Event dispatcher declaration missing 'id' or 'name'");
		return false;
	}
	const QJsonArray paramsArr = obj.value(QStringLiteral("params")).toArray();
	for (const QJsonValue &pv : paramsArr)
	{
		FunctionParam p;
		if (!functionParamFromJson(pv.toObject(), p, errorOut))
			return false;
		out.params.push_back(std::move(p));
	}
	return true;
}

} // namespace

quint64 FunctionGraph::nextId()
{
	return m_nextId++;
}

quint64 FunctionGraph::allocateId()
{
	return nextId();
}

quint64 FunctionGraph::addNode(const QString &descriptorId, const QPointF &pos, const QJsonObject &properties)
{
	NodeInstance node;
	node.id = nextId();
	node.descriptorId = descriptorId;
	node.position = pos;
	node.properties = properties;
	nodes.push_back(std::move(node));
	return nodes.back().id;
}

quint64 FunctionGraph::restoreNode(NodeInstance node)
{
	if (node.id == 0 || findNode(node.id) != nullptr)
		node.id = nextId();
	else
		m_nextId = std::max(m_nextId, node.id + 1);
	nodes.push_back(std::move(node));
	return nodes.back().id;
}

bool FunctionGraph::removeNode(quint64 nodeId)
{
	const auto it = std::find_if(nodes.begin(), nodes.end(), [nodeId](const NodeInstance &n) {
		return n.id == nodeId;
	});
	if (it == nodes.end())
		return false;

	nodes.erase(it);
	wires.erase(
		std::remove_if(wires.begin(), wires.end(), [nodeId](const Wire &w) {
			return w.fromNodeId == nodeId || w.toNodeId == nodeId;
		}),
		wires.end());
	return true;
}

quint64 FunctionGraph::addWire(quint64 fromNodeId, const QString &fromPinId, quint64 toNodeId, const QString &toPinId)
{
	for (const Wire &existing : wires)
	{
		if (existing.fromNodeId == fromNodeId &&
			existing.fromPinId == fromPinId &&
			existing.toNodeId == toNodeId &&
			existing.toPinId == toPinId)
		{
			return existing.id;
		}
	}

	Wire w;
	w.id = nextId();
	w.fromNodeId = fromNodeId;
	w.fromPinId = fromPinId;
	w.toNodeId = toNodeId;
	w.toPinId = toPinId;
	wires.push_back(std::move(w));
	return wires.back().id;
}

bool FunctionGraph::removeWire(quint64 wireId)
{
	const auto it = std::find_if(wires.begin(), wires.end(), [wireId](const Wire &w) {
		return w.id == wireId;
	});
	if (it == wires.end())
		return false;
	wires.erase(it);
	return true;
}

NodeInstance *FunctionGraph::findNode(quint64 nodeId)
{
	for (NodeInstance &n : nodes)
	{
		if (n.id == nodeId)
			return &n;
	}
	return nullptr;
}

const NodeInstance *FunctionGraph::findNode(quint64 nodeId) const
{
	for (const NodeInstance &n : nodes)
	{
		if (n.id == nodeId)
			return &n;
	}
	return nullptr;
}

std::vector<const Wire *> FunctionGraph::incomingWires(quint64 nodeId, const QString &pinId) const
{
	std::vector<const Wire *> result;
	for (const Wire &w : wires)
	{
		if (w.toNodeId == nodeId && (pinId.isEmpty() || w.toPinId == pinId))
			result.push_back(&w);
	}
	return result;
}

std::vector<const Wire *> FunctionGraph::outgoingWires(quint64 nodeId, const QString &pinId) const
{
	std::vector<const Wire *> result;
	for (const Wire &w : wires)
	{
		if (w.fromNodeId == nodeId && (pinId.isEmpty() || w.fromPinId == pinId))
			result.push_back(&w);
	}
	return result;
}

QJsonObject FunctionGraph::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("id")] = id;
	obj[QStringLiteral("name")] = name;
	obj[QStringLiteral("isEventGraph")] = isEventGraph;
	if (isPure)
		obj[QStringLiteral("isPure")] = true;
	if (!accessModifier.isEmpty() && accessModifier != QStringLiteral("private"))
		obj[QStringLiteral("accessModifier")] = accessModifier;
	if (!inputs.empty())
	{
		QJsonArray inArr;
		for (const FunctionParam &p : inputs)
			inArr.append(functionParamToJson(p));
		obj[QStringLiteral("inputs")] = inArr;
	}
	if (!outputs.empty())
	{
		QJsonArray outArr;
		for (const FunctionParam &p : outputs)
			outArr.append(functionParamToJson(p));
		obj[QStringLiteral("outputs")] = outArr;
	}

	QJsonArray nodesArr;
	for (const NodeInstance &n : nodes)
	{
		QJsonObject no;
		no[QStringLiteral("id")] = static_cast<qint64>(n.id);
		no[QStringLiteral("descriptorId")] = n.descriptorId;
		no[QStringLiteral("position")] = pointToJson(n.position);
		if (!n.properties.isEmpty())
			no[QStringLiteral("properties")] = n.properties;
		if (!n.pinDefaultValues.isEmpty())
		{
			QJsonObject defs;
			for (auto it = n.pinDefaultValues.cbegin(); it != n.pinDefaultValues.cend(); ++it)
				defs[it.key()] = it.value();
			no[QStringLiteral("pinDefaultValues")] = defs;
		}
		nodesArr.append(no);
	}
	obj[QStringLiteral("nodes")] = nodesArr;

	QJsonArray wiresArr;
	for (const Wire &w : wires)
	{
		QJsonObject wo;
		wo[QStringLiteral("id")] = static_cast<qint64>(w.id);
		wo[QStringLiteral("fromNodeId")] = static_cast<qint64>(w.fromNodeId);
		wo[QStringLiteral("fromPinId")] = w.fromPinId;
		wo[QStringLiteral("toNodeId")] = static_cast<qint64>(w.toNodeId);
		wo[QStringLiteral("toPinId")] = w.toPinId;
		wiresArr.append(wo);
	}
	obj[QStringLiteral("wires")] = wiresArr;

	if (!comments.empty())
	{
		QJsonArray commentsArr;
		for (const CommentBox &c : comments)
		{
			QJsonObject co;
			co[QStringLiteral("id")] = static_cast<qint64>(c.id);
			co[QStringLiteral("title")] = c.title;
			co[QStringLiteral("position")] = pointToJson(c.position);
			co[QStringLiteral("size")] = sizeToJson(c.size);
			co[QStringLiteral("colorHex")] = c.colorHex;
			commentsArr.append(co);
		}
		obj[QStringLiteral("comments")] = commentsArr;
	}

	return obj;
}

bool FunctionGraph::fromJson(const QJsonObject &json, FunctionGraph &out, QString *errorOut)
{
	out = FunctionGraph();
	out.id = json.value(QStringLiteral("id")).toString(QStringLiteral("event_graph"));
	out.name = json.value(QStringLiteral("name")).toString(QStringLiteral("EventGraph"));
	out.isEventGraph = json.value(QStringLiteral("isEventGraph")).toBool(true);
	out.isPure = json.value(QStringLiteral("isPure")).toBool(false);
	out.accessModifier = json.value(QStringLiteral("accessModifier")).toString(QStringLiteral("private"));

	const QJsonArray inputsArr = json.value(QStringLiteral("inputs")).toArray();
	for (const QJsonValue &v : inputsArr)
	{
		FunctionParam p;
		if (!functionParamFromJson(v.toObject(), p, errorOut))
			return false;
		out.inputs.push_back(std::move(p));
	}

	const QJsonArray outputsArr = json.value(QStringLiteral("outputs")).toArray();
	for (const QJsonValue &v : outputsArr)
	{
		FunctionParam p;
		if (!functionParamFromJson(v.toObject(), p, errorOut))
			return false;
		out.outputs.push_back(std::move(p));
	}

	quint64 maxId = 0;

	const QJsonArray nodesArr = json.value(QStringLiteral("nodes")).toArray();
	for (const QJsonValue &v : nodesArr)
	{
		const QJsonObject no = v.toObject();
		NodeInstance n;
		n.id = static_cast<quint64>(no.value(QStringLiteral("id")).toInteger(0));
		n.descriptorId = no.value(QStringLiteral("descriptorId")).toString();
		if (n.id == 0 || n.descriptorId.isEmpty())
		{
			if (errorOut)
				*errorOut = QStringLiteral("Graph node missing valid 'id' or 'descriptorId'");
			return false;
		}
		n.position = pointFromJson(no.value(QStringLiteral("position")).toObject());
		n.properties = no.value(QStringLiteral("properties")).toObject();

		const QJsonObject defs = no.value(QStringLiteral("pinDefaultValues")).toObject();
		for (auto it = defs.constBegin(); it != defs.constEnd(); ++it)
			n.pinDefaultValues.insert(it.key(), it.value());

		maxId = std::max(maxId, n.id);
		out.nodes.push_back(std::move(n));
	}

	const QJsonArray wiresArr = json.value(QStringLiteral("wires")).toArray();
	for (const QJsonValue &v : wiresArr)
	{
		const QJsonObject wo = v.toObject();
		Wire w;
		w.id = static_cast<quint64>(wo.value(QStringLiteral("id")).toInteger(0));
		w.fromNodeId = static_cast<quint64>(wo.value(QStringLiteral("fromNodeId")).toInteger(0));
		w.fromPinId = wo.value(QStringLiteral("fromPinId")).toString();
		w.toNodeId = static_cast<quint64>(wo.value(QStringLiteral("toNodeId")).toInteger(0));
		w.toPinId = wo.value(QStringLiteral("toPinId")).toString();
		if (w.fromNodeId == 0 || w.toNodeId == 0 || w.fromPinId.isEmpty() || w.toPinId.isEmpty())
		{
			if (errorOut)
				*errorOut = QStringLiteral("Wire missing node/pin endpoint");
			return false;
		}
		if (w.id == 0)
			w.id = maxId + 1;
		maxId = std::max(maxId, w.id);
		out.wires.push_back(std::move(w));
	}

	const QJsonArray commentsArr = json.value(QStringLiteral("comments")).toArray();
	for (const QJsonValue &v : commentsArr)
	{
		const QJsonObject co = v.toObject();
		CommentBox c;
		c.id = static_cast<quint64>(co.value(QStringLiteral("id")).toInteger(0));
		if (c.id == 0)
			c.id = maxId + 1;
		c.title = co.value(QStringLiteral("title")).toString();
		c.position = pointFromJson(co.value(QStringLiteral("position")).toObject());
		c.size = sizeFromJson(co.value(QStringLiteral("size")).toObject());
		c.colorHex = co.value(QStringLiteral("colorHex")).toString(QStringLiteral("#3B4252"));
		maxId = std::max(maxId, c.id);
		out.comments.push_back(std::move(c));
	}

	out.m_nextId = maxId + 1;
	return true;
}

bool isGenericArrayNodeId(const QString &descriptorId)
{
	return descriptorId == QStringLiteral("core.array.make") ||
		descriptorId == QStringLiteral("core.array.for_each") ||
		descriptorId == QStringLiteral("core.array.length") ||
		descriptorId == QStringLiteral("core.array.get") ||
		descriptorId == QStringLiteral("core.array.set") ||
		descriptorId == QStringLiteral("core.array.add") ||
		descriptorId == QStringLiteral("core.array.remove_at") ||
		descriptorId == QStringLiteral("core.array.remove_item") ||
		descriptorId == QStringLiteral("core.array.contains") ||
		descriptorId == QStringLiteral("core.array.find") ||
		descriptorId == QStringLiteral("core.array.clear");
}

BlueprintDocument::BlueprintDocument()
{
	FunctionGraph eg;
	eg.id = QStringLiteral("event_graph");
	eg.name = QStringLiteral("EventGraph");
	eg.isEventGraph = true;
	graphs.push_back(std::move(eg));
}

const VariableDecl *BlueprintDocument::findVariable(const QString &varIdOrName) const
{
	if (varIdOrName.isEmpty())
		return nullptr;
	for (const VariableDecl &v : variables)
	{
		if (v.id == varIdOrName || v.name == varIdOrName)
			return &v;
	}
	return nullptr;
}

const EventDispatcherDecl *BlueprintDocument::findEventDispatcher(const QString &idOrName) const
{
	if (idOrName.isEmpty())
		return nullptr;
	for (const EventDispatcherDecl &d : eventDispatchers)
	{
		if (d.id == idOrName || d.name == idOrName)
			return &d;
	}
	return nullptr;
}

FunctionGraph &BlueprintDocument::eventGraph()
{
	if (graphs.empty())
	{
		FunctionGraph eg;
		eg.id = QStringLiteral("event_graph");
		eg.name = QStringLiteral("EventGraph");
		eg.isEventGraph = true;
		graphs.push_back(std::move(eg));
	}
	return graphs.front();
}

const FunctionGraph &BlueprintDocument::eventGraph() const
{
	return graphs.front();
}

FunctionGraph *BlueprintDocument::findGraph(const QString &graphIdOrName)
{
	if (graphIdOrName.isEmpty())
		return nullptr;
	for (FunctionGraph &g : graphs)
	{
		if (g.id == graphIdOrName || g.name == graphIdOrName)
			return &g;
	}
	return nullptr;
}

const FunctionGraph *BlueprintDocument::findGraph(const QString &graphIdOrName) const
{
	if (graphIdOrName.isEmpty())
		return nullptr;
	for (const FunctionGraph &g : graphs)
	{
		if (g.id == graphIdOrName || g.name == graphIdOrName)
			return &g;
	}
	return nullptr;
}

std::vector<PinDescriptor> BlueprintDocument::resolveNodePins(
	const NodeInstance &node,
	const NodeCatalog &catalog,
	const FunctionGraph *owningGraph) const
{
	const NodeDescriptor *desc = catalog.findNode(node.descriptorId);
	if (!desc)
		return {};

	std::vector<PinDescriptor> resolved = desc->pins;
	if (node.descriptorId == QStringLiteral("core.var.get") ||
		node.descriptorId == QStringLiteral("core.var.set"))
	{
		const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
		if (const VariableDecl *varDecl = findVariable(varRef))
		{
			for (PinDescriptor &p : resolved)
			{
				if (p.kind == PinKind::Data && p.id == QStringLiteral("value"))
				{
					p.typeId = varDecl->typeId;
					p.displayName = varDecl->name;
				}
			}
		}
	}
	else if (node.descriptorId == QStringLiteral("core.func.entry"))
	{
		resolved.clear();
		if (owningGraph)
		{
			if (!owningGraph->isPure)
				resolved.push_back(PinDescriptor::execOut());
			for (const FunctionParam &p : owningGraph->inputs)
				resolved.push_back(PinDescriptor::dataOut(p.id, p.name, p.typeId));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.func.return"))
	{
		resolved.clear();
		if (owningGraph && !owningGraph->isEventGraph)
		{
			if (!owningGraph->isPure)
				resolved.push_back(PinDescriptor::execIn());
			for (const FunctionParam &p : owningGraph->outputs)
				resolved.push_back(PinDescriptor::dataIn(p.id, p.name, p.typeId, p.defaultValue));
		}
		else
		{
			resolved.push_back(PinDescriptor::execIn());
		}
	}
	else if (node.descriptorId == QStringLiteral("core.reroute.data"))
	{
		QString resolvedType = node.properties.value(QStringLiteral("typeId")).toString();
		if (resolvedType.isEmpty())
			resolvedType = QStringLiteral("core.wildcard");
		resolved.clear();
		resolved.push_back(PinDescriptor::dataIn(QStringLiteral("in"), QString(), resolvedType));
		resolved.push_back(PinDescriptor::dataOut(QStringLiteral("out"), QString(), resolvedType));
	}
	else if (node.descriptorId == QStringLiteral("core.flow.sequence"))
	{
		const int pinCount = std::clamp(node.properties.value(QStringLiteral("pinCount")).toInt(2), 2, 32);
		resolved.clear();
		resolved.push_back(PinDescriptor::execIn());
		for (int i = 0; i < pinCount; ++i)
		{
			resolved.push_back(PinDescriptor::execOut(
				QStringLiteral("then_%1").arg(i),
				QStringLiteral("Then %1").arg(i)));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.flow.switch_int"))
	{
		resolved.clear();
		resolved.push_back(PinDescriptor::execIn());
		resolved.push_back(PinDescriptor::dataIn(QStringLiteral("selection"), QStringLiteral("Selection"), QStringLiteral("core.int"), 0));
		resolved.push_back(PinDescriptor::execOut(QStringLiteral("default"), QStringLiteral("Default")));
		const QJsonArray cases = node.properties.value(QStringLiteral("cases")).toArray();
		for (int i = 0; i < cases.size(); ++i)
		{
			const int val = cases[i].toInt(0);
			resolved.push_back(PinDescriptor::execOut(
				QStringLiteral("case_%1").arg(i),
				QString::number(val)));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.flow.switch_string"))
	{
		resolved.clear();
		resolved.push_back(PinDescriptor::execIn());
		resolved.push_back(PinDescriptor::dataIn(QStringLiteral("selection"), QStringLiteral("Selection"), QStringLiteral("core.string"), QString()));
		resolved.push_back(PinDescriptor::execOut(QStringLiteral("default"), QStringLiteral("Default")));
		const QJsonArray cases = node.properties.value(QStringLiteral("cases")).toArray();
		for (int i = 0; i < cases.size(); ++i)
		{
			const QString label = cases[i].toString();
			resolved.push_back(PinDescriptor::execOut(
				QStringLiteral("case_%1").arg(i),
				label.isEmpty() ? QStringLiteral("\"\"") : label));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.flow.switch_enum"))
	{
		resolved.clear();
		const QString enumTypeId = node.properties.value(QStringLiteral("enumTypeId")).toString();
		const QString resolvedEnumType = enumTypeId.isEmpty() ? QStringLiteral("core.any") : enumTypeId;
		resolved.push_back(PinDescriptor::execIn());
		resolved.push_back(PinDescriptor::dataIn(QStringLiteral("selection"), QStringLiteral("Selection"), resolvedEnumType));
		resolved.push_back(PinDescriptor::execOut(QStringLiteral("default"), QStringLiteral("Default")));
		const QJsonArray cases = node.properties.value(QStringLiteral("cases")).toArray();
		for (int i = 0; i < cases.size(); ++i)
		{
			const QString memberName = cases[i].toString();
			resolved.push_back(PinDescriptor::execOut(
				QStringLiteral("case_%1").arg(i),
				memberName.isEmpty() ? QStringLiteral("<Empty>") : memberName));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.event.call_dispatcher"))
	{
		resolved.clear();
		resolved.push_back(PinDescriptor::execIn());
		resolved.push_back(PinDescriptor::execOut());
		const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
		if (const EventDispatcherDecl *disp = findEventDispatcher(dispRef))
		{
			for (const FunctionParam &p : disp->params)
				resolved.push_back(PinDescriptor::dataIn(p.id, p.name, p.typeId, p.defaultValue));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.event.bind_dispatcher"))
	{
		resolved.clear();
		resolved.push_back(PinDescriptor::execIn(QStringLiteral("exec"), QStringLiteral("Bind")));
		resolved.push_back(PinDescriptor::execIn(QStringLiteral("unbind"), QStringLiteral("Unbind")));
		resolved.push_back(PinDescriptor::execOut(QStringLiteral("exec"), QStringLiteral("Exec")));
		resolved.push_back(PinDescriptor::execOut(QStringLiteral("on_event"), QStringLiteral("On Event")));
		const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
		if (const EventDispatcherDecl *disp = findEventDispatcher(dispRef))
		{
			for (const FunctionParam &p : disp->params)
				resolved.push_back(PinDescriptor::dataOut(p.id, p.name, p.typeId));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.func.call"))
	{
		resolved.clear();
		const QString targetRef = node.properties.value(QStringLiteral("graphId")).toString();
		if (const FunctionGraph *target = findGraph(targetRef); target && !target->isEventGraph)
		{
			if (!target->isPure)
			{
				resolved.push_back(PinDescriptor::execIn());
				resolved.push_back(PinDescriptor::execOut());
			}
			for (const FunctionParam &p : target->inputs)
				resolved.push_back(PinDescriptor::dataIn(p.id, p.name, p.typeId, p.defaultValue));
			for (const FunctionParam &p : target->outputs)
				resolved.push_back(PinDescriptor::dataOut(p.id, p.name, p.typeId));
		}
	}
	else if (node.descriptorId == QStringLiteral("core.flow.cast"))
	{
		const QString targetTypeId = node.properties.value(QStringLiteral("targetTypeId")).toString().trimmed();
		const QString resolvedType = targetTypeId.isEmpty() ? QStringLiteral("core.any") : targetTypeId;
		for (PinDescriptor &p : resolved)
		{
			if (p.id == QStringLiteral("result") && p.direction == PinDirection::Out)
				p.typeId = resolvedType;
		}
	}
	else if (isGenericArrayNodeId(node.descriptorId))
	{
		const QString rawElem = node.properties.value(QStringLiteral("elementTypeId")).toString().trimmed();
		const QString elemType = (rawElem.isEmpty() || rawElem == QStringLiteral("core.wildcard") || isArrayTypeId(rawElem))
			? QStringLiteral("core.any")
			: rawElem;
		const QString arrType = makeArrayTypeId(elemType);

		if (node.descriptorId == QStringLiteral("core.array.make"))
		{
			const int itemCount = std::clamp(node.properties.value(QStringLiteral("itemCount")).toInt(2), 0, 32);
			resolved.clear();
			for (int i = 0; i < itemCount; ++i)
			{
				resolved.push_back(PinDescriptor::dataIn(
					QStringLiteral("elem_%1").arg(i),
					QStringLiteral("[%1]").arg(i),
					elemType));
			}
			resolved.push_back(PinDescriptor::dataOut(QStringLiteral("array"), QStringLiteral("Array"), arrType));
		}
		else
		{
			for (PinDescriptor &p : resolved)
			{
				if (p.id == QStringLiteral("array"))
					p.typeId = arrType;
				else if (p.id == QStringLiteral("item") || p.id == QStringLiteral("element"))
					p.typeId = elemType;
			}
		}
	}
	return resolved;
}

QJsonObject BlueprintDocument::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("schemaVersion")] = schemaVersion;
	obj[QStringLiteral("className")] = className;
	if (!namespaceName.isEmpty())
		obj[QStringLiteral("namespaceName")] = namespaceName;
	obj[QStringLiteral("baseClass")] = baseClass;
	if (!outputDirectory.isEmpty())
		obj[QStringLiteral("outputDirectory")] = outputDirectory;
	if (!propertyGuid.isEmpty())
		obj[QStringLiteral("propertyGuid")] = propertyGuid;

	QJsonArray varsArr;
	for (const VariableDecl &v : variables)
		varsArr.append(variableToJson(v));
	obj[QStringLiteral("variables")] = varsArr;

	if (!eventDispatchers.empty())
	{
		QJsonArray dispArr;
		for (const EventDispatcherDecl &d : eventDispatchers)
			dispArr.append(eventDispatcherToJson(d));
		obj[QStringLiteral("eventDispatchers")] = dispArr;
	}

	QJsonArray graphsArr;
	for (const FunctionGraph &g : graphs)
		graphsArr.append(g.toJson());
	obj[QStringLiteral("graphs")] = graphsArr;

	return obj;
}

std::optional<BlueprintDocument> BlueprintDocument::fromJson(const QJsonObject &json, QString *errorOut)
{
	const int ver = json.value(QStringLiteral("schemaVersion")).toInt(0);
	if (ver != 2)
	{
		if (errorOut)
			*errorOut = QStringLiteral("Unsupported blueprint schemaVersion: %1 (expected 2)").arg(ver);
		return std::nullopt;
	}

	BlueprintDocument doc;
	doc.schemaVersion = ver;
	doc.className = json.value(QStringLiteral("className")).toString(QStringLiteral("NewBlueprintComponent"));
	doc.namespaceName = json.value(QStringLiteral("namespaceName")).toString();
	doc.baseClass = json.value(QStringLiteral("baseClass")).toString(QStringLiteral("Component"));
	doc.outputDirectory = json.value(QStringLiteral("outputDirectory")).toString();
	doc.propertyGuid = json.value(QStringLiteral("propertyGuid")).toString();

	const QJsonArray varsArr = json.value(QStringLiteral("variables")).toArray();
	for (const QJsonValue &v : varsArr)
	{
		VariableDecl decl;
		if (!variableFromJson(v.toObject(), decl, errorOut))
			return std::nullopt;
		doc.variables.push_back(std::move(decl));
	}

	const QJsonArray dispArr = json.value(QStringLiteral("eventDispatchers")).toArray();
	for (const QJsonValue &v : dispArr)
	{
		EventDispatcherDecl disp;
		if (!eventDispatcherFromJson(v.toObject(), disp, errorOut))
			return std::nullopt;
		doc.eventDispatchers.push_back(std::move(disp));
	}

	doc.graphs.clear();
	const QJsonArray graphsArr = json.value(QStringLiteral("graphs")).toArray();
	for (const QJsonValue &v : graphsArr)
	{
		FunctionGraph g;
		if (!FunctionGraph::fromJson(v.toObject(), g, errorOut))
			return std::nullopt;
		doc.graphs.push_back(std::move(g));
	}
	if (doc.graphs.empty())
	{
		FunctionGraph eg;
		eg.id = QStringLiteral("event_graph");
		eg.name = QStringLiteral("EventGraph");
		eg.isEventGraph = true;
		doc.graphs.push_back(std::move(eg));
	}

	return doc;
}

std::optional<BlueprintDocument> BlueprintDocument::fromLegacyV1Json(
	const QJsonObject &json,
	const NodeCatalog &catalog,
	const QString &fallbackClassName,
	QString *summaryOut)
{
	const QJsonValue nodesVal = json.value(QStringLiteral("nodes"));
	if (!nodesVal.isArray())
		return std::nullopt;

	auto sanitizeIdent = [](QString raw, const QString &fallback) -> QString {
		raw.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]+")), QStringLiteral("_"));
		raw = raw.trimmed();
		while (raw.startsWith(QLatin1Char('_')))
			raw.remove(0, 1);
		if (raw.isEmpty())
			return fallback;
		if (raw[0].isDigit())
			raw.prepend(QLatin1Char('_'));
		return raw;
	};

	auto mapLegacyType = [](const QString &csType) -> QString {
		const QString t = csType.trimmed().toLower();
		if (t == QStringLiteral("double"))
			return QStringLiteral("core.double");
		if (t == QStringLiteral("int"))
			return QStringLiteral("core.int");
		if (t == QStringLiteral("bool"))
			return QStringLiteral("core.bool");
		if (t == QStringLiteral("string"))
			return QStringLiteral("core.string");
		if (t == QStringLiteral("vec3") || t == QStringLiteral("dvec3"))
			return QStringLiteral("unigine.vec3");
		if (t == QStringLiteral("node"))
			return QStringLiteral("unigine.node");
		return QStringLiteral("core.float");
	};

	auto parseLegacyInitial = [](const QString &typeId, const QString &raw) -> QJsonValue {
		QString s = raw.trimmed();
		if (typeId == QStringLiteral("core.bool"))
			return s.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
		if (typeId == QStringLiteral("core.int"))
		{
			bool ok = false;
			const int v = s.toInt(&ok);
			return ok ? QJsonValue(v) : QJsonValue(0);
		}
		if (typeId == QStringLiteral("core.float") || typeId == QStringLiteral("core.double"))
		{
			if (s.endsWith(QLatin1Char('f'), Qt::CaseInsensitive))
				s.chop(1);
			bool ok = false;
			const double v = QLocale::c().toDouble(s, &ok);
			return ok ? QJsonValue(v) : QJsonValue(0.0);
		}
		if (typeId == QStringLiteral("core.string"))
		{
			if (s.size() >= 2 && s.front() == QLatin1Char('"') && s.back() == QLatin1Char('"'))
				s = s.mid(1, s.size() - 2);
			return s;
		}
		return QJsonValue();
	};

	BlueprintDocument doc;
	const QString cleanFallback = sanitizeIdent(fallbackClassName, QStringLiteral("MigratedBlueprintComponent"));
	doc.className = sanitizeIdent(json.value(QStringLiteral("className")).toString(), cleanFallback);
	FunctionGraph &g = doc.eventGraph();

	QHash<qint64, quint64> oldToNewNodeId;
	QHash<QString, QString> varNameToId;
	int unmappedCount = 0;

	const QJsonArray nodesArr = nodesVal.toArray();
	for (const QJsonValue &v : nodesArr)
	{
		const QJsonObject no = v.toObject();
		const qint64 oldId = no.value(QStringLiteral("id")).toInteger(-1);
		if (oldId < 0)
			continue;

		const QPointF pos = pointFromJson(no.value(QStringLiteral("position")).toObject());
		const QJsonObject data = no.value(QStringLiteral("internal-data")).toObject();
		const QString modelName = data.value(QStringLiteral("model-name")).toString();

		if (modelName == QStringLiteral("C# Variable"))
		{
			const QString varName = sanitizeIdent(
				data.value(QStringLiteral("var_name")).toString(),
				QStringLiteral("var_%1").arg(oldId));
			const QString typeId = mapLegacyType(data.value(QStringLiteral("cs_type")).toString());
			VariableDecl decl;
			decl.id = QStringLiteral("v1_%1").arg(oldId);
			decl.name = varName;
			decl.typeId = typeId;
			decl.defaultValue = parseLegacyInitial(typeId, data.value(QStringLiteral("initial_value")).toString());
			decl.showInEditor = data.value(QStringLiteral("show_in_editor")).toBool(true);
			doc.variables.push_back(decl);
			varNameToId.insert(varName, decl.id);

			const quint64 newId = g.addNode(
				QStringLiteral("core.var.get"),
				pos,
				{{QStringLiteral("variableId"), decl.id}});
			oldToNewNodeId.insert(oldId, newId);
		}
		else if (modelName == QStringLiteral("Float Constant") ||
			modelName == QStringLiteral("Int Constant") ||
			modelName == QStringLiteral("Bool Constant") ||
			modelName == QStringLiteral("String Constant"))
		{
			VariableDecl decl;
			decl.id = QStringLiteral("v1_const_%1").arg(oldId);
			decl.name = QStringLiteral("const_%1").arg(oldId);
			if (modelName == QStringLiteral("Int Constant"))
			{
				decl.typeId = QStringLiteral("core.int");
				decl.defaultValue = data.value(QStringLiteral("value")).toInt(0);
			}
			else if (modelName == QStringLiteral("Bool Constant"))
			{
				decl.typeId = QStringLiteral("core.bool");
				decl.defaultValue = data.value(QStringLiteral("value")).toBool(false);
			}
			else if (modelName == QStringLiteral("String Constant"))
			{
				decl.typeId = QStringLiteral("core.string");
				decl.defaultValue = data.value(QStringLiteral("value")).toString();
			}
			else
			{
				decl.typeId = QStringLiteral("core.float");
				decl.defaultValue = data.value(QStringLiteral("value")).toDouble(0.0);
			}
			decl.showInEditor = true;
			decl.category = QStringLiteral("MigratedConstants");
			doc.variables.push_back(decl);
			varNameToId.insert(decl.name, decl.id);

			const quint64 newId = g.addNode(
				QStringLiteral("core.var.get"),
				pos,
				{{QStringLiteral("variableId"), decl.id}});
			oldToNewNodeId.insert(oldId, newId);
		}
		else if (modelName == QStringLiteral("Event / Method"))
		{
			const QString method = data.value(QStringLiteral("method_name")).toString(QStringLiteral("Init")).trimmed();
			QString descId = QStringLiteral("core.event.custom");
			QJsonObject props;
			if (method == QStringLiteral("Init"))
				descId = QStringLiteral("core.event.init");
			else if (method == QStringLiteral("Update"))
				descId = QStringLiteral("core.event.update");
			else if (method == QStringLiteral("UpdatePhysics"))
				descId = QStringLiteral("core.event.update_physics");
			else if (method == QStringLiteral("PostUpdate"))
				descId = QStringLiteral("core.event.post_update");
			else if (method == QStringLiteral("Shutdown"))
				descId = QStringLiteral("core.event.shutdown");
			else
			{
				props[QStringLiteral("methodName")] = sanitizeIdent(method, QStringLiteral("OnCustomEvent"));
				const QString params = data.value(QStringLiteral("params")).toString().trimmed();
				if (!params.isEmpty())
					props[QStringLiteral("params")] = params;
			}
			oldToNewNodeId.insert(oldId, g.addNode(descId, pos, props));
		}
		else if (modelName == QStringLiteral("Branch (If)"))
		{
			const quint64 branchId = g.addNode(QStringLiteral("core.flow.branch"), pos);
			oldToNewNodeId.insert(oldId, branchId);
			const QString condName = data.value(QStringLiteral("condition")).toString().trimmed();
			if (!condName.isEmpty() && varNameToId.contains(condName))
			{
				const quint64 getVarId = g.addNode(
					QStringLiteral("core.var.get"),
					pos + QPointF(-210.0, 70.0),
					{{QStringLiteral("variableId"), varNameToId.value(condName)}});
				g.addWire(getVarId, QStringLiteral("value"), branchId, QStringLiteral("condition"));
			}
		}
		else if (modelName == QStringLiteral("Return"))
		{
			oldToNewNodeId.insert(oldId, g.addNode(QStringLiteral("core.flow.return"), pos));
		}
		else if (modelName == QStringLiteral("Add"))
		{
			oldToNewNodeId.insert(oldId, g.addNode(QStringLiteral("core.math.add_float"), pos));
		}
		else if (modelName == QStringLiteral("Subtract"))
		{
			oldToNewNodeId.insert(oldId, g.addNode(QStringLiteral("core.math.sub_float"), pos));
		}
		else if (modelName == QStringLiteral("Multiply"))
		{
			oldToNewNodeId.insert(oldId, g.addNode(QStringLiteral("core.math.mul_float"), pos));
		}
		else if (modelName == QStringLiteral("Divide"))
		{
			oldToNewNodeId.insert(oldId, g.addNode(QStringLiteral("core.math.div_float"), pos));
		}
		else if (modelName == QStringLiteral("Compare Float"))
		{
			static const char *kOps[] = {"==", "!=", "<", "<=", ">", ">="};
			QString opStr = QStringLiteral(">");
			const QJsonValue opVal = data.value(QStringLiteral("op"));
			if (opVal.isString())
			{
				opStr = opVal.toString();
			}
			else if (opVal.isDouble())
			{
				const int idx = opVal.toInt(4);
				if (idx >= 0 && idx < 6)
					opStr = QString::fromLatin1(kOps[idx]);
			}
			oldToNewNodeId.insert(
				oldId,
				g.addNode(QStringLiteral("core.logic.compare_float"), pos, {{QStringLiteral("op"), opStr}}));
		}
		else if (modelName == QStringLiteral("Branch (Select Float)"))
		{
			oldToNewNodeId.insert(oldId, g.addNode(QStringLiteral("core.logic.select_float"), pos));
		}
		else if (modelName == QStringLiteral("Display Float") ||
			modelName == QStringLiteral("Display Bool") ||
			modelName == QStringLiteral("C# Statement / Call"))
		{
			const quint64 newId = g.addNode(QStringLiteral("unigine.debug.log_message"), pos);
			if (NodeInstance *ni = g.findNode(newId))
			{
				const QString title = data.value(QStringLiteral("title")).toString();
				const QString code = data.value(QStringLiteral("code")).toString();
				const QString msg = !code.isEmpty() ? code : (!title.isEmpty() ? title : modelName);
				ni->pinDefaultValues.insert(QStringLiteral("message"), msg);
			}
			oldToNewNodeId.insert(oldId, newId);
			if (modelName == QStringLiteral("C# Statement / Call"))
				++unmappedCount;
		}
		else
		{
			++unmappedCount;
		}
	}

	int wiredCount = 0;
	const QJsonArray connsArr = json.value(QStringLiteral("connections")).toArray();
	for (const QJsonValue &v : connsArr)
	{
		const QJsonObject co = v.toObject();
		const qint64 oldOut = co.value(QStringLiteral("outNodeId")).toInteger(-1);
		const qint64 oldIn = co.value(QStringLiteral("inNodeId")).toInteger(-1);
		const int outIdx = co.value(QStringLiteral("outPortIndex")).toInt(-1);
		const int inIdx = co.value(QStringLiteral("inPortIndex")).toInt(-1);

		if (!oldToNewNodeId.contains(oldOut) || !oldToNewNodeId.contains(oldIn) || outIdx < 0 || inIdx < 0)
			continue;

		const quint64 newOut = oldToNewNodeId.value(oldOut);
		const quint64 newIn = oldToNewNodeId.value(oldIn);
		const NodeInstance *outNode = g.findNode(newOut);
		const NodeInstance *inNode = g.findNode(newIn);
		if (!outNode || !inNode)
			continue;

		std::vector<PinDescriptor> outPins;
		for (PinDescriptor &p : doc.resolveNodePins(*outNode, catalog, &g))
		{
			if (p.direction == PinDirection::Out)
				outPins.push_back(std::move(p));
		}
		std::vector<PinDescriptor> inPins;
		for (PinDescriptor &p : doc.resolveNodePins(*inNode, catalog, &g))
		{
			if (p.direction == PinDirection::In)
				inPins.push_back(std::move(p));
		}

		if (outIdx >= static_cast<int>(outPins.size()) || inIdx >= static_cast<int>(inPins.size()))
			continue;

		g.addWire(newOut, outPins[static_cast<size_t>(outIdx)].id, newIn, inPins[static_cast<size_t>(inIdx)].id);
		++wiredCount;
	}

	if (summaryOut)
	{
		QString s = QStringLiteral("%1 node(s), %2 variable(s), %3 connection(s)")
			.arg(g.nodes.size())
			.arg(doc.variables.size())
			.arg(wiredCount);
		if (unmappedCount > 0)
			s += QStringLiteral(" (%1 legacy C# call(s) converted to Log placeholders)").arg(unmappedCount);
		*summaryOut = s;
	}

	return doc;
}

bool VariableDecl::operator==(const VariableDecl &other) const
{
	return id == other.id &&
		name == other.name &&
		typeId == other.typeId &&
		defaultValue == other.defaultValue &&
		showInEditor == other.showInEditor &&
		category == other.category &&
		tooltip == other.tooltip;
}

bool NodeInstance::operator==(const NodeInstance &other) const
{
	return id == other.id &&
		descriptorId == other.descriptorId &&
		position == other.position &&
		properties == other.properties &&
		pinDefaultValues == other.pinDefaultValues;
}

bool Wire::operator==(const Wire &other) const
{
	return id == other.id &&
		fromNodeId == other.fromNodeId &&
		fromPinId == other.fromPinId &&
		toNodeId == other.toNodeId &&
		toPinId == other.toPinId;
}

bool CommentBox::operator==(const CommentBox &other) const
{
	return id == other.id &&
		title == other.title &&
		position == other.position &&
		size == other.size &&
		colorHex == other.colorHex;
}

bool FunctionParam::operator==(const FunctionParam &other) const
{
	return id == other.id &&
		name == other.name &&
		typeId == other.typeId &&
		defaultValue == other.defaultValue;
}

bool EventDispatcherDecl::operator==(const EventDispatcherDecl &other) const
{
	return id == other.id &&
		name == other.name &&
		params == other.params;
}

bool FunctionGraph::operator==(const FunctionGraph &other) const
{
	return id == other.id &&
		name == other.name &&
		isEventGraph == other.isEventGraph &&
		isPure == other.isPure &&
		accessModifier == other.accessModifier &&
		inputs == other.inputs &&
		outputs == other.outputs &&
		nodes == other.nodes &&
		wires == other.wires &&
		comments == other.comments;
}

bool BlueprintDocument::operator==(const BlueprintDocument &other) const
{
	return schemaVersion == other.schemaVersion &&
		className == other.className &&
		namespaceName == other.namespaceName &&
		baseClass == other.baseClass &&
		outputDirectory == other.outputDirectory &&
		propertyGuid == other.propertyGuid &&
		variables == other.variables &&
		eventDispatchers == other.eventDispatchers &&
		graphs == other.graphs;
}

} // namespace LogicGraph::Core
