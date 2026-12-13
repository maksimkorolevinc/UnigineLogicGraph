#include "NodeCatalog.h"

#include <QJsonArray>

#include <utility>

namespace LogicGraph::Core
{

namespace
{

QJsonObject pinToJson(const PinDescriptor &pin)
{
	QJsonObject obj;
	obj[QStringLiteral("id")] = pin.id;
	obj[QStringLiteral("displayName")] = pin.displayName;
	obj[QStringLiteral("direction")] = (pin.direction == PinDirection::In)
		? QStringLiteral("in")
		: QStringLiteral("out");
	obj[QStringLiteral("kind")] = (pin.kind == PinKind::Exec)
		? QStringLiteral("exec")
		: QStringLiteral("data");
	obj[QStringLiteral("typeId")] = pin.typeId;
	if (!pin.defaultValue.isUndefined() && !pin.defaultValue.isNull())
		obj[QStringLiteral("defaultValue")] = pin.defaultValue;
	obj[QStringLiteral("allowMultipleConnections")] = pin.allowMultipleConnections;
	if (!pin.tooltip.isEmpty())
		obj[QStringLiteral("tooltip")] = pin.tooltip;
	return obj;
}

bool pinFromJson(const QJsonObject &obj, PinDescriptor &out, QString *errorOut)
{
	out.id = obj.value(QStringLiteral("id")).toString();
	if (out.id.isEmpty())
	{
		if (errorOut)
			*errorOut = QStringLiteral("Pin descriptor missing 'id'");
		return false;
	}
	out.displayName = obj.value(QStringLiteral("displayName")).toString(out.id);

	const QString dirStr = obj.value(QStringLiteral("direction")).toString(QStringLiteral("in"));
	out.direction = (dirStr == QStringLiteral("out")) ? PinDirection::Out : PinDirection::In;

	const QString kindStr = obj.value(QStringLiteral("kind")).toString(QStringLiteral("data"));
	out.kind = (kindStr == QStringLiteral("exec")) ? PinKind::Exec : PinKind::Data;

	out.typeId = obj.value(QStringLiteral("typeId")).toString(
		out.kind == PinKind::Exec ? QStringLiteral("core.exec") : QStringLiteral("core.any"));
	out.defaultValue = obj.value(QStringLiteral("defaultValue"));

	if (obj.contains(QStringLiteral("allowMultipleConnections")))
	{
		out.allowMultipleConnections = obj.value(QStringLiteral("allowMultipleConnections")).toBool();
	}
	else
	{
		out.allowMultipleConnections = (out.kind == PinKind::Exec)
			? (out.direction == PinDirection::In)
			: (out.direction == PinDirection::Out);
	}
	out.tooltip = obj.value(QStringLiteral("tooltip")).toString();
	return true;
}

QJsonObject bindingToJson(const NodeBinding &b)
{
	QJsonObject obj;
	obj[QStringLiteral("kind")] = b.kind;
	if (!b.templateText.isEmpty())
		obj[QStringLiteral("templateText")] = b.templateText;
	if (!b.outputExpressions.isEmpty())
	{
		QJsonObject exprs;
		for (auto it = b.outputExpressions.cbegin(); it != b.outputExpressions.cend(); ++it)
			exprs[it.key()] = it.value();
		obj[QStringLiteral("outputExpressions")] = exprs;
	}
	if (!b.requiredUsings.isEmpty())
		obj[QStringLiteral("requiredUsings")] = QJsonArray::fromStringList(b.requiredUsings);
	return obj;
}

NodeBinding bindingFromJson(const QJsonObject &obj)
{
	NodeBinding b;
	b.kind = obj.value(QStringLiteral("kind")).toString();
	b.templateText = obj.value(QStringLiteral("templateText")).toString();
	const QJsonObject exprs = obj.value(QStringLiteral("outputExpressions")).toObject();
	for (auto it = exprs.constBegin(); it != exprs.constEnd(); ++it)
		b.outputExpressions.insert(it.key(), it.value().toString());
	const QJsonArray usings = obj.value(QStringLiteral("requiredUsings")).toArray();
	for (const QJsonValue &v : usings)
	{
		const QString u = v.toString();
		if (!u.isEmpty())
			b.requiredUsings.push_back(u);
	}
	return b;
}

} // namespace

const PinDescriptor *NodeDescriptor::findPin(const QString &pinId, PinDirection direction) const
{
	for (const PinDescriptor &p : pins)
	{
		if (p.direction == direction && p.id == pinId)
			return &p;
	}
	return nullptr;
}

void NodeCatalog::registerNode(NodeDescriptor desc)
{
	if (desc.id.isEmpty())
		return;
	const auto [it, inserted] = m_nodes.emplace(desc.id, desc);
	if (inserted)
	{
		m_order.push_back(desc.id);
	}
	else
	{
		it->second = std::move(desc);
	}
}

const NodeDescriptor *NodeCatalog::findNode(const QString &id) const
{
	const auto it = m_nodes.find(id);
	return it != m_nodes.end() ? &it->second : nullptr;
}

std::vector<const NodeDescriptor *> NodeCatalog::allNodes() const
{
	std::vector<const NodeDescriptor *> result;
	result.reserve(m_order.size());
	for (const QString &id : m_order)
	{
		if (const auto *desc = findNode(id))
			result.push_back(desc);
	}
	return result;
}

std::vector<const NodeDescriptor *> NodeCatalog::searchNodes(
	const QString &query,
	const TypeRegistry *types,
	const TypeId &fromOutType,
	const TypeId &toInType) const
{
	const QString trimmedQuery = query.trimmed();
	std::vector<const NodeDescriptor *> result;

	for (const QString &id : m_order)
	{
		const NodeDescriptor *desc = findNode(id);
		if (!desc)
			continue;

		if (!trimmedQuery.isEmpty())
		{
			const bool matchesText =
				desc->title.contains(trimmedQuery, Qt::CaseInsensitive) ||
				desc->category.contains(trimmedQuery, Qt::CaseInsensitive) ||
				desc->id.contains(trimmedQuery, Qt::CaseInsensitive) ||
				desc->tooltip.contains(trimmedQuery, Qt::CaseInsensitive);
			if (!matchesText)
				continue;
		}

		if (!fromOutType.isEmpty())
		{
			bool hasMatchingIn = false;
			for (const PinDescriptor &pin : desc->pins)
			{
				if (pin.direction != PinDirection::In)
					continue;
				if (types ? types->canConnect(fromOutType, pin.typeId) : (fromOutType == pin.typeId))
				{
					hasMatchingIn = true;
					break;
				}
			}
			if (!hasMatchingIn)
				continue;
		}

		if (!toInType.isEmpty())
		{
			bool hasMatchingOut = false;
			for (const PinDescriptor &pin : desc->pins)
			{
				if (pin.direction != PinDirection::Out)
					continue;
				if (types ? types->canConnect(pin.typeId, toInType) : (pin.typeId == toInType))
				{
					hasMatchingOut = true;
					break;
				}
			}
			if (!hasMatchingOut)
				continue;
		}

		result.push_back(desc);
	}

	return result;
}

QJsonObject NodeCatalog::saveToJson() const
{
	QJsonArray nodesArr;
	for (const QString &id : m_order)
	{
		const NodeDescriptor *desc = findNode(id);
		if (!desc)
			continue;

		QJsonObject obj;
		obj[QStringLiteral("id")] = desc->id;
		obj[QStringLiteral("title")] = desc->title;
		obj[QStringLiteral("category")] = desc->category;
		if (!desc->tooltip.isEmpty())
			obj[QStringLiteral("tooltip")] = desc->tooltip;
		if (!desc->headerColorHex.isEmpty())
			obj[QStringLiteral("headerColorHex")] = desc->headerColorHex;
		obj[QStringLiteral("isPure")] = desc->isPure;
		obj[QStringLiteral("isEntryPoint")] = desc->isEntryPoint;

		QJsonArray pinsArr;
		for (const PinDescriptor &p : desc->pins)
			pinsArr.append(pinToJson(p));
		obj[QStringLiteral("pins")] = pinsArr;

		obj[QStringLiteral("binding")] = bindingToJson(desc->binding);
		if (!desc->defaultProperties.isEmpty())
			obj[QStringLiteral("defaultProperties")] = desc->defaultProperties;

		nodesArr.append(obj);
	}

	QJsonObject root;
	root[QStringLiteral("schemaVersion")] = 1;
	root[QStringLiteral("nodes")] = nodesArr;
	return root;
}

bool NodeCatalog::loadFromJson(const QJsonObject &root, QString *errorOut)
{
	if (!root.contains(QStringLiteral("nodes")) || !root.value(QStringLiteral("nodes")).isArray())
	{
		if (errorOut)
			*errorOut = QStringLiteral("Node catalog JSON missing 'nodes' array");
		return false;
	}

	const QJsonArray arr = root.value(QStringLiteral("nodes")).toArray();
	for (const QJsonValue &val : arr)
	{
		if (!val.isObject())
			continue;
		const QJsonObject obj = val.toObject();
		NodeDescriptor desc;
		desc.id = obj.value(QStringLiteral("id")).toString();
		if (desc.id.isEmpty())
		{
			if (errorOut)
				*errorOut = QStringLiteral("Node descriptor missing 'id'");
			return false;
		}
		desc.title = obj.value(QStringLiteral("title")).toString(desc.id);
		desc.category = obj.value(QStringLiteral("category")).toString(QStringLiteral("Misc"));
		desc.tooltip = obj.value(QStringLiteral("tooltip")).toString();
		desc.headerColorHex = obj.value(QStringLiteral("headerColorHex")).toString();
		desc.isPure = obj.value(QStringLiteral("isPure")).toBool(true);
		desc.isEntryPoint = obj.value(QStringLiteral("isEntryPoint")).toBool(false);

		const QJsonArray pinsArr = obj.value(QStringLiteral("pins")).toArray();
		for (const QJsonValue &pv : pinsArr)
		{
			PinDescriptor pin;
			if (!pinFromJson(pv.toObject(), pin, errorOut))
				return false;
			desc.pins.push_back(std::move(pin));
		}

		desc.binding = bindingFromJson(obj.value(QStringLiteral("binding")).toObject());
		desc.defaultProperties = obj.value(QStringLiteral("defaultProperties")).toObject();
		registerNode(std::move(desc));
	}

	return true;
}

} // namespace LogicGraph::Core
