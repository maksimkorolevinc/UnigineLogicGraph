#include "BlueprintGraph.h"

#include <QJsonArray>

#include <algorithm>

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

} // namespace LogicGraph::Core
