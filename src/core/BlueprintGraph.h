#pragma once

#include "NodeCatalog.h"
#include "TypeSystem.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QSizeF>
#include <QString>

#include <optional>
#include <vector>

namespace LogicGraph::Core
{

struct VariableDecl
{
	QString id;
	QString name;
	TypeId typeId;
	QJsonValue defaultValue;
	bool showInEditor = true;
	QString category;
	QString tooltip;

	bool operator==(const VariableDecl &other) const;
	bool operator!=(const VariableDecl &other) const { return !(*this == other); }
};

struct NodeInstance
{
	quint64 id = 0;
	QString descriptorId;
	QPointF position;
	QJsonObject properties;
	QHash<QString, QJsonValue> pinDefaultValues;

	bool operator==(const NodeInstance &other) const;
	bool operator!=(const NodeInstance &other) const { return !(*this == other); }
};

struct Wire
{
	quint64 id = 0;
	quint64 fromNodeId = 0;
	QString fromPinId;
	quint64 toNodeId = 0;
	QString toPinId;

	bool operator==(const Wire &other) const;
	bool operator!=(const Wire &other) const { return !(*this == other); }
};

struct CommentBox
{
	quint64 id = 0;
	QString title;
	QPointF position;
	QSizeF size{400.0, 260.0};
	QString colorHex = QStringLiteral("#3B4252");

	bool operator==(const CommentBox &other) const;
	bool operator!=(const CommentBox &other) const { return !(*this == other); }
};

struct FunctionParam
{
	QString id;
	QString name;
	TypeId typeId;
	QJsonValue defaultValue;

	bool operator==(const FunctionParam &other) const;
	bool operator!=(const FunctionParam &other) const { return !(*this == other); }
};

struct EventDispatcherDecl
{
	QString id;
	QString name;
	std::vector<FunctionParam> params;

	bool operator==(const EventDispatcherDecl &other) const;
	bool operator!=(const EventDispatcherDecl &other) const { return !(*this == other); }
};

class FunctionGraph
{
public:
	QString id;
	QString name;
	bool isEventGraph = true;
	bool isPure = false;
	QString accessModifier = QStringLiteral("private");
	std::vector<FunctionParam> inputs;
	std::vector<FunctionParam> outputs;
	std::vector<NodeInstance> nodes;
	std::vector<Wire> wires;
	std::vector<CommentBox> comments;

	quint64 addNode(const QString &descriptorId, const QPointF &pos = QPointF(), const QJsonObject &properties = {});
	quint64 restoreNode(NodeInstance node);
	bool removeNode(quint64 nodeId);
	quint64 addWire(quint64 fromNodeId, const QString &fromPinId, quint64 toNodeId, const QString &toPinId);
	bool removeWire(quint64 wireId);
	quint64 allocateId();

	NodeInstance *findNode(quint64 nodeId);
	const NodeInstance *findNode(quint64 nodeId) const;
	std::vector<const Wire *> incomingWires(quint64 nodeId, const QString &pinId = {}) const;
	std::vector<const Wire *> outgoingWires(quint64 nodeId, const QString &pinId = {}) const;

	QJsonObject toJson() const;
	static bool fromJson(const QJsonObject &json, FunctionGraph &out, QString *errorOut = nullptr);

	bool operator==(const FunctionGraph &other) const;
	bool operator!=(const FunctionGraph &other) const { return !(*this == other); }

private:
	quint64 nextId();
	quint64 m_nextId = 1;
};

class BlueprintDocument
{
public:
	int schemaVersion = 2;
	QString className = QStringLiteral("NewBlueprintComponent");
	QString namespaceName;
	QString baseClass = QStringLiteral("Component");
	QString outputDirectory;
	QString propertyGuid;
	std::vector<VariableDecl> variables;
	std::vector<EventDispatcherDecl> eventDispatchers;
	std::vector<FunctionGraph> graphs;

	BlueprintDocument();

	const VariableDecl *findVariable(const QString &varIdOrName) const;
	const EventDispatcherDecl *findEventDispatcher(const QString &idOrName) const;
	FunctionGraph &eventGraph();
	const FunctionGraph &eventGraph() const;
	FunctionGraph *findGraph(const QString &graphIdOrName);
	const FunctionGraph *findGraph(const QString &graphIdOrName) const;

	std::vector<PinDescriptor> resolveNodePins(
		const NodeInstance &node,
		const NodeCatalog &catalog,
		const FunctionGraph *owningGraph = nullptr) const;

	QJsonObject toJson() const;
	static std::optional<BlueprintDocument> fromJson(const QJsonObject &json, QString *errorOut = nullptr);
	static std::optional<BlueprintDocument> fromLegacyV1Json(
		const QJsonObject &json,
		const NodeCatalog &catalog,
		const QString &fallbackClassName = {},
		QString *summaryOut = nullptr);

	bool operator==(const BlueprintDocument &other) const;
	bool operator!=(const BlueprintDocument &other) const { return !(*this == other); }
};

bool isGenericArrayNodeId(const QString &descriptorId);

} // namespace LogicGraph::Core
