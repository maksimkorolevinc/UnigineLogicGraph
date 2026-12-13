#pragma once

#include "BlueprintGraph.h"
#include "NodeCatalog.h"
#include "TypeSystem.h"

#include <QByteArray>
#include <QJsonObject>
#include <QPointF>

#include <optional>
#include <vector>

namespace LogicGraph::Core
{

inline constexpr const char *kClipboardMimeFormat = "application/x-logicgraph-clipboard";
inline constexpr const char *kClipboardFormatId = "unigine.logicgraph.clipboard";
inline constexpr int kClipboardFormatVersion = 1;

struct ClipboardPayload
{
	std::vector<NodeInstance> nodes;
	std::vector<Wire> wires;
	std::vector<CommentBox> comments;

	bool isEmpty() const { return nodes.empty() && comments.empty(); }
};

struct PasteResult
{
	std::vector<quint64> createdNodeIds;
	std::vector<quint64> createdCommentIds;
	std::vector<Wire> createdWires;
	int skippedNodeCount = 0;
};

/** Serializes selected nodes (excluding non-duplicable entry nodes), internal wires, and comment boxes. */
std::optional<ClipboardPayload> serializeClipboardSelection(
	const FunctionGraph &graph,
	const std::vector<quint64> &selectedNodeIds,
	const std::vector<quint64> &selectedCommentIds);

QJsonObject clipboardPayloadToJson(const ClipboardPayload &payload);
QByteArray clipboardPayloadToBytes(const ClipboardPayload &payload);

/** Parses UTF-8 JSON bytes into a validated clipboard payload, or nullopt if foreign or empty. */
std::optional<ClipboardPayload> parseClipboardJson(const QByteArray &utf8Bytes);

QPointF clipboardPayloadCenter(const ClipboardPayload &payload);

/** Clones payload nodes, wires, and comment boxes into targetGraph with fresh IDs and offset delta. */
PasteResult pasteClipboardPayload(
	BlueprintDocument &targetDoc,
	FunctionGraph &targetGraph,
	const ClipboardPayload &payload,
	const TypeRegistry &types,
	const NodeCatalog &catalog,
	const QPointF &delta);

} // namespace LogicGraph::Core
