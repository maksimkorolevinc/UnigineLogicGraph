#pragma once

#include "TypeSystem.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <unordered_map>
#include <vector>

namespace LogicGraph::Core
{

enum class PinDirection
{
	In,
	Out
};

enum class PinKind
{
	Exec,
	Data
};

struct PinDescriptor
{
	QString id;
	QString displayName;
	PinDirection direction = PinDirection::In;
	PinKind kind = PinKind::Data;
	TypeId typeId;
	QJsonValue defaultValue;
	bool allowMultipleConnections = false;
	QString tooltip;

	static PinDescriptor execIn(QString id = QStringLiteral("exec"), QString displayName = QStringLiteral("Exec"), QString tooltip = {})
	{
		return PinDescriptor{
			std::move(id),
			std::move(displayName),
			PinDirection::In,
			PinKind::Exec,
			QStringLiteral("core.exec"),
			QJsonValue(),
			true,
			std::move(tooltip)
		};
	}

	static PinDescriptor execOut(QString id = QStringLiteral("exec"), QString displayName = QStringLiteral("Exec"), QString tooltip = {})
	{
		return PinDescriptor{
			std::move(id),
			std::move(displayName),
			PinDirection::Out,
			PinKind::Exec,
			QStringLiteral("core.exec"),
			QJsonValue(),
			false,
			std::move(tooltip)
		};
	}

	static PinDescriptor dataIn(
		QString id,
		QString displayName,
		TypeId typeId,
		QJsonValue defaultVal = QJsonValue(),
		QString tooltip = {})
	{
		return PinDescriptor{
			std::move(id),
			std::move(displayName),
			PinDirection::In,
			PinKind::Data,
			std::move(typeId),
			std::move(defaultVal),
			false,
			std::move(tooltip)
		};
	}

	static PinDescriptor dataOut(
		QString id,
		QString displayName,
		TypeId typeId,
		QString tooltip = {})
	{
		return PinDescriptor{
			std::move(id),
			std::move(displayName),
			PinDirection::Out,
			PinKind::Data,
			std::move(typeId),
			QJsonValue(),
			true,
			std::move(tooltip)
		};
	}
};

struct NodeBinding
{
	QString kind; // Open string: "emitter", "expr", "multi_out_expr", "stmt", or custom backend kind
	QString templateText;
	QHash<QString, QString> outputExpressions;
	QStringList requiredUsings;
};

struct NodeDescriptor
{
	QString id;
	QString title;
	QString category;
	QString tooltip;
	QString headerColorHex;
	bool isPure = true;
	bool isEntryPoint = false;
	std::vector<PinDescriptor> pins;
	NodeBinding binding;
	QJsonObject defaultProperties;

	const PinDescriptor *findPin(const QString &pinId, PinDirection direction) const;
};

class NodeCatalog
{
public:
	void registerNode(NodeDescriptor desc);
	const NodeDescriptor *findNode(const QString &id) const;
	std::vector<const NodeDescriptor *> allNodes() const;

	std::vector<const NodeDescriptor *> searchNodes(
		const QString &query,
		const TypeRegistry *types = nullptr,
		const TypeId &fromOutType = {},
		const TypeId &toInType = {}) const;

	QJsonObject saveToJson() const;
	bool loadFromJson(const QJsonObject &root, QString *errorOut = nullptr);

private:
	std::unordered_map<QString, NodeDescriptor> m_nodes;
	std::vector<QString> m_order;
};

} // namespace LogicGraph::Core
