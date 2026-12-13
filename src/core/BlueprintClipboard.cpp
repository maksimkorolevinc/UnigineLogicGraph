#include "BlueprintClipboard.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRectF>
#include <QSet>
#include <QSizeF>

#include <algorithm>

namespace LogicGraph::Core
{

namespace
{

const CommentBox *findCommentInGraph(const FunctionGraph &graph, quint64 commentId)
{
	for (const CommentBox &c : graph.comments)
	{
		if (c.id == commentId)
			return &c;
	}
	return nullptr;
}

const PinDescriptor *findPin(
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

} // namespace

std::optional<ClipboardPayload> serializeClipboardSelection(
	const FunctionGraph &graph,
	const std::vector<quint64> &selectedNodeIds,
	const std::vector<quint64> &selectedCommentIds)
{
	ClipboardPayload payload;
	QSet<quint64> copiedNodeIds;

	for (quint64 nid : selectedNodeIds)
	{
		if (nid == 0 || copiedNodeIds.contains(nid))
			continue;
		const NodeInstance *node = graph.findNode(nid);
		if (!node || node->descriptorId == QStringLiteral("core.func.entry"))
			continue;
		copiedNodeIds.insert(nid);
		payload.nodes.push_back(*node);
	}

	for (const Wire &w : graph.wires)
	{
		if (copiedNodeIds.contains(w.fromNodeId) && copiedNodeIds.contains(w.toNodeId))
			payload.wires.push_back(w);
	}

	QSet<quint64> copiedCommentIds;
	for (quint64 cid : selectedCommentIds)
	{
		if (cid == 0 || copiedCommentIds.contains(cid))
			continue;
		if (const CommentBox *comment = findCommentInGraph(graph, cid))
		{
			copiedCommentIds.insert(cid);
			payload.comments.push_back(*comment);
		}
	}

	if (payload.isEmpty())
		return std::nullopt;
	return payload;
}

QJsonObject clipboardPayloadToJson(const ClipboardPayload &payload)
{
	QJsonObject root;
	root[QStringLiteral("format")] = QString::fromLatin1(kClipboardFormatId);
	root[QStringLiteral("version")] = kClipboardFormatVersion;

	QJsonArray nodesArr;
	for (const NodeInstance &n : payload.nodes)
	{
		QJsonObject no;
		no[QStringLiteral("id")] = static_cast<qint64>(n.id);
		no[QStringLiteral("descriptorId")] = n.descriptorId;

		QJsonObject posObj;
		posObj[QStringLiteral("x")] = n.position.x();
		posObj[QStringLiteral("y")] = n.position.y();
		no[QStringLiteral("position")] = posObj;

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
	root[QStringLiteral("nodes")] = nodesArr;

	QJsonArray wiresArr;
	for (const Wire &w : payload.wires)
	{
		QJsonObject wo;
		wo[QStringLiteral("fromNodeId")] = static_cast<qint64>(w.fromNodeId);
		wo[QStringLiteral("fromPinId")] = w.fromPinId;
		wo[QStringLiteral("toNodeId")] = static_cast<qint64>(w.toNodeId);
		wo[QStringLiteral("toPinId")] = w.toPinId;
		wiresArr.append(wo);
	}
	root[QStringLiteral("wires")] = wiresArr;

	QJsonArray commentsArr;
	for (const CommentBox &c : payload.comments)
	{
		QJsonObject co;
		co[QStringLiteral("id")] = static_cast<qint64>(c.id);
		co[QStringLiteral("title")] = c.title;

		QJsonObject posObj;
		posObj[QStringLiteral("x")] = c.position.x();
		posObj[QStringLiteral("y")] = c.position.y();
		co[QStringLiteral("position")] = posObj;

		QJsonObject sizeObj;
		sizeObj[QStringLiteral("w")] = c.size.width();
		sizeObj[QStringLiteral("h")] = c.size.height();
		co[QStringLiteral("size")] = sizeObj;

		co[QStringLiteral("colorHex")] = c.colorHex;
		commentsArr.append(co);
	}
	root[QStringLiteral("comments")] = commentsArr;

	return root;
}

QByteArray clipboardPayloadToBytes(const ClipboardPayload &payload)
{
	return QJsonDocument(clipboardPayloadToJson(payload)).toJson(QJsonDocument::Compact);
}

std::optional<ClipboardPayload> parseClipboardJson(const QByteArray &utf8Bytes)
{
	if (utf8Bytes.trimmed().isEmpty())
		return std::nullopt;

	QJsonParseError err{};
	const QJsonDocument doc = QJsonDocument::fromJson(utf8Bytes, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject())
		return std::nullopt;

	const QJsonObject root = doc.object();
	if (root.value(QStringLiteral("format")).toString() != QString::fromLatin1(kClipboardFormatId))
		return std::nullopt;
	if (root.value(QStringLiteral("version")).toInt(-1) != kClipboardFormatVersion)
		return std::nullopt;

	ClipboardPayload payload;

	const QJsonArray nodesArr = root.value(QStringLiteral("nodes")).toArray();
	for (const QJsonValue &nv : nodesArr)
	{
		const QJsonObject no = nv.toObject();
		const qint64 rawId = no.value(QStringLiteral("id")).toInteger(0);
		const QString descId = no.value(QStringLiteral("descriptorId")).toString();
		if (rawId <= 0 || descId.isEmpty())
			continue;

		NodeInstance ni;
		ni.id = static_cast<quint64>(rawId);
		ni.descriptorId = descId;
		const QJsonObject posObj = no.value(QStringLiteral("position")).toObject();
		ni.position = QPointF(posObj.value(QStringLiteral("x")).toDouble(0.0), posObj.value(QStringLiteral("y")).toDouble(0.0));
		ni.properties = no.value(QStringLiteral("properties")).toObject();

		const QJsonObject defs = no.value(QStringLiteral("pinDefaultValues")).toObject();
		for (auto it = defs.constBegin(); it != defs.constEnd(); ++it)
			ni.pinDefaultValues.insert(it.key(), it.value());

		payload.nodes.push_back(std::move(ni));
	}

	const QJsonArray wiresArr = root.value(QStringLiteral("wires")).toArray();
	for (const QJsonValue &wv : wiresArr)
	{
		const QJsonObject wo = wv.toObject();
		const qint64 fromId = wo.value(QStringLiteral("fromNodeId")).toInteger(0);
		const QString fromPin = wo.value(QStringLiteral("fromPinId")).toString();
		const qint64 toId = wo.value(QStringLiteral("toNodeId")).toInteger(0);
		const QString toPin = wo.value(QStringLiteral("toPinId")).toString();
		if (fromId <= 0 || toId <= 0 || fromPin.isEmpty() || toPin.isEmpty())
			continue;

		Wire w;
		w.fromNodeId = static_cast<quint64>(fromId);
		w.fromPinId = fromPin;
		w.toNodeId = static_cast<quint64>(toId);
		w.toPinId = toPin;
		payload.wires.push_back(std::move(w));
	}

	const QJsonArray commentsArr = root.value(QStringLiteral("comments")).toArray();
	for (const QJsonValue &cv : commentsArr)
	{
		const QJsonObject co = cv.toObject();
		CommentBox c;
		c.id = static_cast<quint64>(std::max<qint64>(0, co.value(QStringLiteral("id")).toInteger(0)));
		c.title = co.value(QStringLiteral("title")).toString(QStringLiteral("Comment"));
		const QJsonObject posObj = co.value(QStringLiteral("position")).toObject();
		c.position = QPointF(posObj.value(QStringLiteral("x")).toDouble(0.0), posObj.value(QStringLiteral("y")).toDouble(0.0));
		const QJsonObject sizeObj = co.value(QStringLiteral("size")).toObject();
		c.size = QSizeF(
			std::max(160.0, sizeObj.value(QStringLiteral("w")).toDouble(400.0)),
			std::max(100.0, sizeObj.value(QStringLiteral("h")).toDouble(260.0)));
		c.colorHex = co.value(QStringLiteral("colorHex")).toString(QStringLiteral("#52555C"));
		payload.comments.push_back(std::move(c));
	}

	if (payload.isEmpty())
		return std::nullopt;
	return payload;
}

QPointF clipboardPayloadCenter(const ClipboardPayload &payload)
{
	QRectF bounds;
	for (const NodeInstance &n : payload.nodes)
		bounds |= QRectF(n.position, QSizeF(180.0, 80.0));
	for (const CommentBox &c : payload.comments)
		bounds |= QRectF(c.position, c.size);
	return bounds.isEmpty() ? QPointF() : bounds.center();
}

PasteResult pasteClipboardPayload(
	BlueprintDocument &targetDoc,
	FunctionGraph &targetGraph,
	const ClipboardPayload &payload,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QPointF &delta)
{
	PasteResult res;
	QHash<quint64, quint64> idMap;

	for (const NodeInstance &n : payload.nodes)
	{
		if (n.descriptorId == QStringLiteral("core.func.entry"))
			continue;
		if (targetGraph.isEventGraph && n.descriptorId == QStringLiteral("core.func.return"))
		{
			++res.skippedNodeCount;
			continue;
		}
		if (catalog.findNode(n.descriptorId) == nullptr)
		{
			++res.skippedNodeCount;
			continue;
		}

		NodeInstance cloned = n;
		cloned.id = targetGraph.allocateId();
		cloned.position = n.position + delta;
		const quint64 newId = cloned.id;
		targetGraph.nodes.push_back(std::move(cloned));
		idMap.insert(n.id, newId);
		res.createdNodeIds.push_back(newId);
	}

	for (const Wire &w : payload.wires)
	{
		const quint64 newFrom = idMap.value(w.fromNodeId, 0);
		const quint64 newTo = idMap.value(w.toNodeId, 0);
		if (newFrom == 0 || newTo == 0 || newFrom == newTo)
			continue;

		const NodeInstance *fromNode = targetGraph.findNode(newFrom);
		const NodeInstance *toNode = targetGraph.findNode(newTo);
		if (!fromNode || !toNode)
			continue;

		const auto fromPins = targetDoc.resolveNodePins(*fromNode, catalog, &targetGraph);
		const auto toPins = targetDoc.resolveNodePins(*toNode, catalog, &targetGraph);
		const PinDescriptor *outPin = findPin(fromPins, w.fromPinId, PinDirection::Out);
		const PinDescriptor *inPin = findPin(toPins, w.toPinId, PinDirection::In);
		if (!outPin || !inPin)
			continue;

		if (!types.canConnect(outPin->typeId, inPin->typeId))
			continue;

		if (!outPin->allowMultipleConnections && !targetGraph.outgoingWires(newFrom, w.fromPinId).empty())
			continue;
		if (!inPin->allowMultipleConnections && !targetGraph.incomingWires(newTo, w.toPinId).empty())
			continue;

		const quint64 wireId = targetGraph.addWire(newFrom, w.fromPinId, newTo, w.toPinId);
		res.createdWires.push_back(Wire{wireId, newFrom, w.fromPinId, newTo, w.toPinId});
	}

	for (const CommentBox &c : payload.comments)
	{
		CommentBox cloned = c;
		cloned.id = targetGraph.allocateId();
		cloned.position = c.position + delta;
		cloned.size = QSizeF(std::max(160.0, cloned.size.width()), std::max(100.0, cloned.size.height()));
		if (cloned.title.trimmed().isEmpty())
			cloned.title = QStringLiteral("Comment");
		if (cloned.colorHex.trimmed().isEmpty())
			cloned.colorHex = QStringLiteral("#52555C");
		const quint64 newCid = cloned.id;
		targetGraph.comments.push_back(std::move(cloned));
		res.createdCommentIds.push_back(newCid);
	}

	return res;
}

} // namespace LogicGraph::Core
