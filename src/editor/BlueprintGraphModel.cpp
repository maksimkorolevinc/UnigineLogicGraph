#include "BlueprintGraphModel.h"

#include "../core/CoreNodes.h"

#include <QtNodes/ConnectionStyle>
#include <QtNodes/NodeData>
#include <QtNodes/NodeStyle>
#include <QtNodes/StyleCollection>

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHashFunctions>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QUndoCommand>
#include <QUuid>

#include <algorithm>
#include <queue>
#include <unordered_set>

namespace LogicGraph::Editor
{

namespace
{

QtNodes::NodeId toQtNodeId(quint64 id)
{
	return static_cast<QtNodes::NodeId>(id);
}

quint64 toCoreId(QtNodes::NodeId id)
{
	return static_cast<quint64>(id);
}

QString formatCompactValuePreview(const QString &typeId, const QJsonValue &val, const Core::TypeRegistry &types)
{
	if (val.isUndefined() || val.isNull())
		return {};

	if (typeId == QStringLiteral("unigine.node") && val.toString() == QStringLiteral("__self_node"))
		return QStringLiteral("Self");
	if (typeId == QStringLiteral("core.bool"))
		return val.toBool() ? QStringLiteral("true") : QStringLiteral("false");
	if (typeId == QStringLiteral("core.int"))
		return QString::number(val.toInt());
	if (typeId == QStringLiteral("core.float") || typeId == QStringLiteral("core.double"))
		return QLocale::c().toString(val.toDouble(), 'g', 4);
	if (typeId == QStringLiteral("core.string"))
	{
		const QString s = val.toString();
		if (s.isEmpty())
			return QStringLiteral("\"\"");
		return s.size() > 14
			? QStringLiteral("\"%1...\"").arg(s.left(12))
			: QStringLiteral("\"%1\"").arg(s);
	}
	if (val.isArray())
	{
		const QJsonArray arr = val.toArray();
		QStringList parts;
		for (int i = 0; i < arr.size() && i < 4; ++i)
			parts << QLocale::c().toString(arr[i].toDouble(), 'g', 3);
		return QStringLiteral("(%1)").arg(parts.join(QStringLiteral(", ")));
	}
	if (val.isString())
	{
		const QString s = val.toString();
		const Core::TypeDescriptor *td = types.findType(typeId);
		if (td && td->valueEditorKind == QStringLiteral("enum") && s.contains(QLatin1Char('.')))
			return s.section(QLatin1Char('.'), -1);
		return s.size() > 14 ? (s.left(12) + QStringLiteral("...")) : s;
	}
	return {};
}

} // namespace

class DocumentSnapshotCommand final : public QUndoCommand
{
public:
	DocumentSnapshotCommand(
		BlueprintGraphModel *model,
		const QString &label,
		BlueprintGraphModel::UndoSnapshot before,
		BlueprintGraphModel::UndoSnapshot after,
		int mergeKey,
		bool requireTimeWindow)
		: QUndoCommand(label)
		, m_model(model)
		, m_before(std::move(before))
		, m_after(std::move(after))
		, m_mergeKey(mergeKey)
		, m_requireTimeWindow(requireTimeWindow)
		, m_timestampMs(QDateTime::currentMSecsSinceEpoch())
	{
	}

	void undo() override
	{
		m_firstRedo = false;
		if (m_model)
			m_model->restoreUndoSnapshot(m_before);
	}

	void redo() override
	{
		if (m_firstRedo)
		{
			m_firstRedo = false;
			return;
		}
		if (m_model)
			m_model->restoreUndoSnapshot(m_after);
	}

	int id() const override { return m_mergeKey; }

	bool mergeWith(const QUndoCommand *other) override
	{
		if (m_mergeKey < 0 || !other || other->id() != m_mergeKey)
			return false;
		const auto *o = static_cast<const DocumentSnapshotCommand *>(other);
		if (o->m_model != m_model)
			return false;
		if (m_requireTimeWindow && (o->m_timestampMs - m_timestampMs) > 600)
			return false;
		m_after = o->m_after;
		m_timestampMs = o->m_timestampMs;
		return true;
	}

private:
	BlueprintGraphModel *m_model = nullptr;
	BlueprintGraphModel::UndoSnapshot m_before;
	BlueprintGraphModel::UndoSnapshot m_after;
	int m_mergeKey = -1;
	bool m_requireTimeWindow = false;
	qint64 m_timestampMs = 0;
	bool m_firstRedo = true;
};

BlueprintGraphModel::BlueprintGraphModel(QObject *parent)
	: m_types(Core::TypeRegistry::createDefault())
{
	setParent(parent);
	m_undoStack.setUndoLimit(100);
	Core::registerCoreNodes(m_catalog);
	syncStylesFromRegistry();
}

int BlueprintGraphModel::computeMergeKey(UndoMergeMode mode, const QString &targetKey) const
{
	if (mode == UndoMergeMode::None)
		return -1;
	const size_t h = qHashMulti(
		0,
		static_cast<int>(mode),
		m_mergeEpoch,
		m_activeGraphId,
		targetKey);
	return static_cast<int>((h & 0x7FFFFFFFu) | 1u);
}

void BlueprintGraphModel::beginUndoTransaction(
	const QString &label,
	UndoMergeMode mergeMode,
	const QString &mergeTargetKey)
{
	if (m_restoringSnapshot)
		return;

	if (m_txDepth == 0)
	{
		m_txBefore = UndoSnapshot{m_doc, m_activeGraphId};
		m_txLabel = label;
		m_txMergeMode = mergeMode;
		m_txMergeTargetKey = mergeTargetKey;
		m_txActive = true;
	}
	++m_txDepth;
}

void BlueprintGraphModel::endUndoTransaction()
{
	if (m_restoringSnapshot || m_txDepth <= 0)
		return;

	--m_txDepth;
	if (m_txDepth > 0 || !m_txActive)
		return;

	m_txActive = false;
	UndoSnapshot after{m_doc, m_activeGraphId};
	if (m_txBefore.doc == after.doc && m_txBefore.activeGraphId == after.activeGraphId)
		return;

	const int mergeKey = computeMergeKey(m_txMergeMode, m_txMergeTargetKey);
	const bool requireTimeWindow = (m_txMergeMode == UndoMergeMode::InspectorEdit);
	m_undoStack.push(new DocumentSnapshotCommand(
		this,
		m_txLabel,
		std::move(m_txBefore),
		std::move(after),
		mergeKey,
		requireTimeWindow));
}

void BlueprintGraphModel::cancelUndoTransaction()
{
	if (m_restoringSnapshot || m_txDepth <= 0)
		return;

	--m_txDepth;
	if (m_txDepth <= 0)
	{
		m_txDepth = 0;
		m_txActive = false;
	}
}

void BlueprintGraphModel::breakUndoMerge()
{
	++m_mergeEpoch;
	if (m_mergeEpoch == 0)
		m_mergeEpoch = 1;
}

void BlueprintGraphModel::clearUndoHistory()
{
	m_txDepth = 0;
	m_txActive = false;
	m_undoStack.clear();
	breakUndoMerge();
}

void BlueprintGraphModel::setUndoClean()
{
	m_undoStack.setClean();
	breakUndoMerge();
}

void BlueprintGraphModel::restoreUndoSnapshot(const UndoSnapshot &snapshot)
{
	struct RestoreGuard
	{
		bool &flag;
		explicit RestoreGuard(bool &f) : flag(f) { flag = true; }
		~RestoreGuard() { flag = false; }
	} guard(m_restoringSnapshot);

	m_nodeSizes.clear();
	m_validationStates.clear();
	m_pausedGraphId.clear();
	m_pausedNodeId = 0;
	m_doc = snapshot.doc;
	m_activeGraphId = m_doc.findGraph(snapshot.activeGraphId)
		? snapshot.activeGraphId
		: m_doc.eventGraph().id;

	Q_EMIT modelReset();
	reapplyActiveGraphDiagnostics();
	Q_EMIT variablesChanged();
	Q_EMIT eventDispatchersChanged();
	Q_EMIT graphsChanged();
	Q_EMIT commentsChanged();
	Q_EMIT activeGraphChanged(m_activeGraphId);
	Q_EMIT documentMetaChanged();
	Q_EMIT breakpointsChanged();
}

QtNodes::NodeId BlueprintGraphModel::newNodeId()
{
	return toQtNodeId(activeGraph().allocateId());
}

Core::FunctionGraph &BlueprintGraphModel::activeGraph()
{
	if (Core::FunctionGraph *g = m_doc.findGraph(m_activeGraphId))
		return *g;
	Core::FunctionGraph &eg = m_doc.eventGraph();
	m_activeGraphId = eg.id;
	return eg;
}

const Core::FunctionGraph &BlueprintGraphModel::activeGraph() const
{
	if (const Core::FunctionGraph *g = m_doc.findGraph(m_activeGraphId))
		return *g;
	return m_doc.eventGraph();
}

bool BlueprintGraphModel::setActiveGraph(const QString &graphId)
{
	const Core::FunctionGraph *g = m_doc.findGraph(graphId);
	if (!g)
		return false;
	if (m_activeGraphId == g->id)
		return true;

	m_nodeSizes.clear();
	m_validationStates.clear();
	m_activeGraphId = g->id;
	Q_EMIT modelReset();
	reapplyActiveGraphDiagnostics();
	Q_EMIT activeGraphChanged(m_activeGraphId);
	return true;
}

std::unordered_set<QtNodes::NodeId> BlueprintGraphModel::allNodeIds() const
{
	std::unordered_set<QtNodes::NodeId> ids;
	for (const Core::NodeInstance &n : activeGraph().nodes)
		ids.insert(toQtNodeId(n.id));
	return ids;
}

std::vector<Core::PinDescriptor> BlueprintGraphModel::resolvedPins(
	QtNodes::NodeId nodeId,
	QtNodes::PortType portType) const
{
	const Core::FunctionGraph &g = activeGraph();
	const Core::NodeInstance *node = g.findNode(toCoreId(nodeId));
	if (!node)
		return {};

	const Core::PinDirection targetDir = (portType == QtNodes::PortType::In)
		? Core::PinDirection::In
		: Core::PinDirection::Out;

	std::vector<Core::PinDescriptor> filtered;
	for (Core::PinDescriptor &p : m_doc.resolveNodePins(*node, m_catalog, &g))
	{
		if (p.direction == targetDir)
			filtered.push_back(std::move(p));
	}
	return filtered;
}

std::optional<Core::PinDescriptor> BlueprintGraphModel::pinDescriptor(
	QtNodes::NodeId nodeId,
	QtNodes::PortType portType,
	QtNodes::PortIndex index) const
{
	const auto pins = resolvedPins(nodeId, portType);
	if (index >= pins.size())
		return std::nullopt;
	return pins[index];
}

int BlueprintGraphModel::findPortIndex(
	QtNodes::NodeId nodeId,
	QtNodes::PortType portType,
	const QString &pinId) const
{
	const auto pins = resolvedPins(nodeId, portType);
	for (size_t i = 0; i < pins.size(); ++i)
	{
		if (pins[i].id == pinId)
			return static_cast<int>(i);
	}
	return -1;
}

std::unordered_set<QtNodes::ConnectionId> BlueprintGraphModel::allConnectionIds(QtNodes::NodeId const nodeId) const
{
	std::unordered_set<QtNodes::ConnectionId> result;
	const Core::FunctionGraph &g = activeGraph();

	for (const Core::Wire &w : g.wires)
	{
		if (w.fromNodeId != toCoreId(nodeId) && w.toNodeId != toCoreId(nodeId))
			continue;

		const int outIdx = findPortIndex(toQtNodeId(w.fromNodeId), QtNodes::PortType::Out, w.fromPinId);
		const int inIdx = findPortIndex(toQtNodeId(w.toNodeId), QtNodes::PortType::In, w.toPinId);
		if (outIdx >= 0 && inIdx >= 0)
		{
			result.insert(QtNodes::ConnectionId{
				toQtNodeId(w.fromNodeId),
				static_cast<QtNodes::PortIndex>(outIdx),
				toQtNodeId(w.toNodeId),
				static_cast<QtNodes::PortIndex>(inIdx)
			});
		}
	}
	return result;
}

std::unordered_set<QtNodes::ConnectionId> BlueprintGraphModel::connections(
	QtNodes::NodeId nodeId,
	QtNodes::PortType portType,
	QtNodes::PortIndex index) const
{
	std::unordered_set<QtNodes::ConnectionId> result;
	const auto pinOpt = pinDescriptor(nodeId, portType, index);
	if (!pinOpt)
		return result;

	const Core::FunctionGraph &g = activeGraph();
	for (const Core::Wire &w : g.wires)
	{
		if (portType == QtNodes::PortType::Out)
		{
			if (w.fromNodeId == toCoreId(nodeId) && w.fromPinId == pinOpt->id)
			{
				const int inIdx = findPortIndex(toQtNodeId(w.toNodeId), QtNodes::PortType::In, w.toPinId);
				if (inIdx >= 0)
				{
					result.insert(QtNodes::ConnectionId{
						nodeId,
						index,
						toQtNodeId(w.toNodeId),
						static_cast<QtNodes::PortIndex>(inIdx)
					});
				}
			}
		}
		else if (portType == QtNodes::PortType::In)
		{
			if (w.toNodeId == toCoreId(nodeId) && w.toPinId == pinOpt->id)
			{
				const int outIdx = findPortIndex(toQtNodeId(w.fromNodeId), QtNodes::PortType::Out, w.fromPinId);
				if (outIdx >= 0)
				{
					result.insert(QtNodes::ConnectionId{
						toQtNodeId(w.fromNodeId),
						static_cast<QtNodes::PortIndex>(outIdx),
						nodeId,
						index
					});
				}
			}
		}
	}
	return result;
}

bool BlueprintGraphModel::connectionExists(QtNodes::ConnectionId const connectionId) const
{
	const auto outPin = pinDescriptor(connectionId.outNodeId, QtNodes::PortType::Out, connectionId.outPortIndex);
	const auto inPin = pinDescriptor(connectionId.inNodeId, QtNodes::PortType::In, connectionId.inPortIndex);
	if (!outPin || !inPin)
		return false;

	for (const Core::Wire &w : activeGraph().wires)
	{
		if (w.fromNodeId == toCoreId(connectionId.outNodeId) &&
			w.fromPinId == outPin->id &&
			w.toNodeId == toCoreId(connectionId.inNodeId) &&
			w.toPinId == inPin->id)
		{
			return true;
		}
	}
	return false;
}

QtNodes::NodeId BlueprintGraphModel::addNode(QString const nodeType)
{
	const Core::NodeDescriptor *desc = m_catalog.findNode(nodeType);
	if (!desc)
		return QtNodes::InvalidNodeId;

	ScopedUndoTransaction tx(this, QStringLiteral("Add Node"));
	const quint64 id = activeGraph().addNode(nodeType, QPointF(), desc->defaultProperties);
	const QtNodes::NodeId qid = toQtNodeId(id);
	Q_EMIT nodeCreated(qid);
	return qid;
}

QtNodes::NodeId BlueprintGraphModel::addNodeWithProperties(
	const QString &descriptorId,
	const QPointF &pos,
	const QJsonObject &properties)
{
	const Core::NodeDescriptor *desc = m_catalog.findNode(descriptorId);
	if (!desc)
		return QtNodes::InvalidNodeId;

	ScopedUndoTransaction tx(this, QStringLiteral("Add Node"));
	QJsonObject merged = desc->defaultProperties;
	for (auto it = properties.constBegin(); it != properties.constEnd(); ++it)
		merged[it.key()] = it.value();

	const quint64 id = activeGraph().addNode(descriptorId, pos, merged);
	const QtNodes::NodeId qid = toQtNodeId(id);
	Q_EMIT nodeCreated(qid);
	return qid;
}

bool BlueprintGraphModel::wouldCreateDataCycle(QtNodes::NodeId outNodeId, QtNodes::NodeId inNodeId) const
{
	if (outNodeId == inNodeId)
		return true;

	std::queue<quint64> q;
	std::unordered_set<quint64> visited;
	q.push(toCoreId(inNodeId));
	visited.insert(toCoreId(inNodeId));

	const Core::FunctionGraph &g = activeGraph();
	while (!q.empty())
	{
		const quint64 cur = q.front();
		q.pop();
		if (cur == toCoreId(outNodeId))
			return true;

		const Core::NodeInstance *curNode = g.findNode(cur);
		if (!curNode)
			continue;
		const auto pins = m_doc.resolveNodePins(*curNode, m_catalog, &g);

		for (const Core::Wire *w : g.outgoingWires(cur))
		{
			bool isDataWire = true;
			for (const Core::PinDescriptor &p : pins)
			{
				if (p.direction == Core::PinDirection::Out && p.id == w->fromPinId)
				{
					isDataWire = (p.kind == Core::PinKind::Data);
					break;
				}
			}
			if (isDataWire && !visited.count(w->toNodeId))
			{
				visited.insert(w->toNodeId);
				q.push(w->toNodeId);
			}
		}
	}
	return false;
}

bool BlueprintGraphModel::connectionPossible(QtNodes::ConnectionId const connectionId) const
{
	if (connectionId.outNodeId == connectionId.inNodeId)
		return false;
	if (connectionExists(connectionId))
		return false;

	const auto outPin = pinDescriptor(connectionId.outNodeId, QtNodes::PortType::Out, connectionId.outPortIndex);
	const auto inPin = pinDescriptor(connectionId.inNodeId, QtNodes::PortType::In, connectionId.inPortIndex);
	if (!outPin || !inPin)
		return false;

	if (!m_types.canConnect(outPin->typeId, inPin->typeId))
		return false;

	if (!outPin->allowMultipleConnections &&
		!connections(connectionId.outNodeId, QtNodes::PortType::Out, connectionId.outPortIndex).empty())
	{
		return false;
	}
	if (!inPin->allowMultipleConnections &&
		!connections(connectionId.inNodeId, QtNodes::PortType::In, connectionId.inPortIndex).empty())
	{
		return false;
	}

	if (outPin->kind == Core::PinKind::Data && inPin->kind == Core::PinKind::Data)
	{
		if (wouldCreateDataCycle(connectionId.outNodeId, connectionId.inNodeId))
			return false;
	}

	return true;
}

void BlueprintGraphModel::addConnection(QtNodes::ConnectionId const connectionId)
{
	if (connectionExists(connectionId))
		return;

	const auto outPin = pinDescriptor(connectionId.outNodeId, QtNodes::PortType::Out, connectionId.outPortIndex);
	const auto inPin = pinDescriptor(connectionId.inNodeId, QtNodes::PortType::In, connectionId.inPortIndex);
	if (!outPin || !inPin)
		return;

	ScopedUndoTransaction tx(this, QStringLiteral("Connect"));
	activeGraph().addWire(
		toCoreId(connectionId.outNodeId),
		outPin->id,
		toCoreId(connectionId.inNodeId),
		inPin->id);

	bool specializeOutReroute = false;
	bool specializeInReroute = false;
	if (Core::NodeInstance *outNode = activeGraph().findNode(toCoreId(connectionId.outNodeId));
		outNode && outNode->descriptorId == QStringLiteral("core.reroute.data"))
	{
		const QString curT = outNode->properties.value(QStringLiteral("typeId")).toString();
		if ((curT.isEmpty() || m_types.isWildcardType(curT)) && !m_types.isWildcardType(inPin->typeId))
		{
			outNode->properties[QStringLiteral("typeId")] = inPin->typeId;
			specializeOutReroute = true;
		}
	}
	if (Core::NodeInstance *inNode = activeGraph().findNode(toCoreId(connectionId.inNodeId));
		inNode && inNode->descriptorId == QStringLiteral("core.reroute.data"))
	{
		const QString curT = inNode->properties.value(QStringLiteral("typeId")).toString();
		if ((curT.isEmpty() || m_types.isWildcardType(curT)) && !m_types.isWildcardType(outPin->typeId))
		{
			inNode->properties[QStringLiteral("typeId")] = outPin->typeId;
			specializeInReroute = true;
		}
	}

	auto trySpecializeArrayNode = [&](QtNodes::NodeId targetNid, const Core::PinDescriptor &thisPin, const Core::PinDescriptor &peerPin) -> bool {
		Core::NodeInstance *node = activeGraph().findNode(toCoreId(targetNid));
		if (!node || !Core::isGenericArrayNodeId(node->descriptorId))
			return false;
		const QString curElem = node->properties.value(QStringLiteral("elementTypeId")).toString().trimmed();
		if (!curElem.isEmpty() && !m_types.isWildcardType(curElem))
			return false;

		QString candidateElem;
		if (thisPin.id == QStringLiteral("array") && Core::isArrayTypeId(peerPin.typeId))
		{
			const QString inner = Core::arrayElementTypeId(peerPin.typeId);
			if (!m_types.isWildcardType(inner))
				candidateElem = inner;
		}
		else if ((thisPin.id == QStringLiteral("item") ||
				  thisPin.id == QStringLiteral("element") ||
				  thisPin.id.startsWith(QStringLiteral("elem_"))) &&
				 !Core::isArrayTypeId(peerPin.typeId) &&
				 !m_types.isWildcardType(peerPin.typeId) &&
				 peerPin.typeId != QStringLiteral("core.exec"))
		{
			candidateElem = peerPin.typeId;
		}

		if (candidateElem.isEmpty())
			return false;
		node->properties[QStringLiteral("elementTypeId")] = candidateElem;
		return true;
	};
	const bool specializedOutArray = trySpecializeArrayNode(connectionId.outNodeId, *outPin, *inPin);
	const bool specializedInArray = trySpecializeArrayNode(connectionId.inNodeId, *inPin, *outPin);
	Q_UNUSED(specializedInArray);

	bool rebuiltSwitchPorts = false;
	if (Core::NodeInstance *inNode = activeGraph().findNode(toCoreId(connectionId.inNodeId));
		inNode && inNode->descriptorId == QStringLiteral("core.flow.switch_enum") &&
		inPin->id == QStringLiteral("selection"))
	{
		const Core::TypeDescriptor *outTd = m_types.findType(outPin->typeId);
		if (outTd && outTd->valueEditorKind == QStringLiteral("enum") &&
			inNode->properties.value(QStringLiteral("enumTypeId")).toString().isEmpty())
		{
			inNode->properties[QStringLiteral("enumTypeId")] = outPin->typeId;
			QJsonArray seedCases;
			for (int i = 0; i < outTd->enumValues.size() && i < 8; ++i)
				seedCases.append(outTd->enumValues[i]);
			inNode->properties[QStringLiteral("cases")] = seedCases;
			rebuiltSwitchPorts = true;
		}
	}

	Q_EMIT connectionCreated(connectionId);
	if (specializeOutReroute || specializedOutArray)
		Q_EMIT nodeUpdated(connectionId.outNodeId);
	Q_EMIT nodeUpdated(connectionId.inNodeId);
	if (rebuiltSwitchPorts)
	{
		m_nodeSizes.clear();
		m_validationStates.clear();
		Q_EMIT aboutToRebuildNodePorts(connectionId.inNodeId);
		Q_EMIT modelReset();
		reapplyActiveGraphDiagnostics();
	}
	Q_UNUSED(specializeInReroute);
}

bool BlueprintGraphModel::isRerouteNode(QtNodes::NodeId nodeId) const
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	return node &&
		(node->descriptorId == QStringLiteral("core.reroute.exec") ||
		 node->descriptorId == QStringLiteral("core.reroute.data"));
}

QtNodes::NodeId BlueprintGraphModel::insertRerouteOnConnection(
	QtNodes::ConnectionId const &cid,
	const QPointF &scenePos)
{
	if (!connectionExists(cid))
		return QtNodes::InvalidNodeId;

	const auto outPin = pinDescriptor(cid.outNodeId, QtNodes::PortType::Out, cid.outPortIndex);
	const auto inPin = pinDescriptor(cid.inNodeId, QtNodes::PortType::In, cid.inPortIndex);
	if (!outPin || !inPin)
		return QtNodes::InvalidNodeId;

	ScopedUndoTransaction tx(this, QStringLiteral("Insert Reroute"));
	const bool isExec = (outPin->kind == Core::PinKind::Exec);
	QJsonObject props;
	if (!isExec)
		props[QStringLiteral("typeId")] = outPin->typeId;

	const QString descId = isExec ? QStringLiteral("core.reroute.exec") : QStringLiteral("core.reroute.data");
	const QtNodes::NodeId rerouteId = addNodeWithProperties(descId, scenePos - QPointF(20.0, 18.0), props);
	if (rerouteId == QtNodes::InvalidNodeId)
		return QtNodes::InvalidNodeId;

	deleteConnection(cid);

	const QtNodes::ConnectionId cid1{cid.outNodeId, cid.outPortIndex, rerouteId, 0};
	const QtNodes::ConnectionId cid2{rerouteId, 0, cid.inNodeId, cid.inPortIndex};
	if (connectionPossible(cid1))
		addConnection(cid1);
	if (connectionPossible(cid2))
		addConnection(cid2);

	return rerouteId;
}

bool BlueprintGraphModel::nodeExists(QtNodes::NodeId const nodeId) const
{
	return activeGraph().findNode(toCoreId(nodeId)) != nullptr;
}

QString BlueprintGraphModel::nodeCaption(QtNodes::NodeId nodeId) const
{
	const Core::FunctionGraph &g = activeGraph();
	const Core::NodeInstance *node = g.findNode(toCoreId(nodeId));
	if (!node)
		return {};

	if (node->descriptorId == QStringLiteral("core.func.entry"))
		return g.name;

	if (node->descriptorId == QStringLiteral("core.func.return"))
		return QStringLiteral("Return");

	if (node->descriptorId == QStringLiteral("core.func.call"))
	{
		const QString ref = node->properties.value(QStringLiteral("graphId")).toString();
		if (const Core::FunctionGraph *target = m_doc.findGraph(ref); target && !target->isEventGraph)
			return target->isPure ? (target->name + QStringLiteral(" (Pure)")) : target->name;
		return QStringLiteral("Call <Missing>");
	}

	if (node->descriptorId == QStringLiteral("core.var.get") ||
		node->descriptorId == QStringLiteral("core.var.set"))
	{
		const QString varRef = node->properties.value(QStringLiteral("variableId")).toString();
		const Core::VariableDecl *v = m_doc.findVariable(varRef);
		const QString prefix = (node->descriptorId == QStringLiteral("core.var.get"))
			? QStringLiteral("Get ")
			: QStringLiteral("Set ");
		return v ? (prefix + v->name) : (prefix + QStringLiteral("<Unbound>"));
	}

	if (node->descriptorId == QStringLiteral("core.event.custom"))
	{
		const QString m = node->properties.value(QStringLiteral("methodName")).toString();
		if (!m.isEmpty())
			return QStringLiteral("Event ") + m;
	}

	if (node->descriptorId == QStringLiteral("core.event.call_dispatcher") ||
		node->descriptorId == QStringLiteral("core.event.bind_dispatcher"))
	{
		const QString dispRef = node->properties.value(QStringLiteral("dispatcherId")).toString();
		const Core::EventDispatcherDecl *disp = m_doc.findEventDispatcher(dispRef);
		const QString prefix = (node->descriptorId == QStringLiteral("core.event.call_dispatcher"))
			? QStringLiteral("Call ")
			: QStringLiteral("Bind ");
		return disp ? (prefix + disp->name) : (prefix + QStringLiteral("<Unbound>"));
	}

	if (node->descriptorId == QStringLiteral("core.flow.switch_enum"))
	{
		const QString enumTypeId = node->properties.value(QStringLiteral("enumTypeId")).toString();
		if (const Core::TypeDescriptor *td = m_types.findType(enumTypeId))
			return QStringLiteral("Switch on %1").arg(td->displayName);
		return QStringLiteral("Switch on Enum");
	}

	if (node->descriptorId == QStringLiteral("core.flow.cast"))
	{
		const QString targetTypeId = node->properties.value(QStringLiteral("targetTypeId")).toString().trimmed();
		if (const Core::TypeDescriptor *td = m_types.findType(targetTypeId))
			return QStringLiteral("Cast To %1").arg(td->displayName);
		return QStringLiteral("Cast To <Select Type>");
	}

	if (node->descriptorId == QStringLiteral("core.array.make"))
	{
		const QString elemTypeId = node->properties.value(QStringLiteral("elementTypeId")).toString().trimmed();
		if (!elemTypeId.isEmpty() && !m_types.isWildcardType(elemTypeId))
		{
			if (const Core::TypeDescriptor *td = m_types.findType(elemTypeId))
				return QStringLiteral("Make %1 Array").arg(td->displayName);
		}
	}

	if (node->descriptorId == QStringLiteral("core.logic.compare_float"))
	{
		const QString op = node->properties.value(QStringLiteral("op")).toString(QStringLiteral(">"));
		return QStringLiteral("Float %1 Float").arg(op);
	}
	if (node->descriptorId == QStringLiteral("core.logic.compare_int"))
	{
		const QString op = node->properties.value(QStringLiteral("op")).toString(QStringLiteral("=="));
		return QStringLiteral("Int %1 Int").arg(op);
	}

	const Core::NodeDescriptor *desc = m_catalog.findNode(node->descriptorId);
	return desc ? desc->title : node->descriptorId;
}

QColor BlueprintGraphModel::nodeHeaderColor(QtNodes::NodeId nodeId) const
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return QColor(86, 88, 92);

	if (node->descriptorId == QStringLiteral("core.func.call"))
	{
		const QString ref = node->properties.value(QStringLiteral("graphId")).toString();
		if (const Core::FunctionGraph *target = m_doc.findGraph(ref); target && target->isPure)
			return QColor(59, 117, 102);
		return QColor(63, 111, 138);
	}

	const Core::NodeDescriptor *desc = m_catalog.findNode(node->descriptorId);
	if (desc && !desc->headerColorHex.isEmpty())
	{
		const QColor c(desc->headerColorHex);
		if (c.isValid())
			return c;
	}
	return QColor(86, 88, 92);
}

QVariant BlueprintGraphModel::nodeData(QtNodes::NodeId nodeId, QtNodes::NodeRole role) const
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return {};

	const Core::NodeDescriptor *desc = m_catalog.findNode(node->descriptorId);

	switch (role)
	{
	case QtNodes::NodeRole::Type:
		return node->descriptorId;
	case QtNodes::NodeRole::Position:
		return node->position;
	case QtNodes::NodeRole::Size:
		return m_nodeSizes.value(nodeId, QSize(180, 72));
	case QtNodes::NodeRole::CaptionVisible:
		return !isRerouteNode(nodeId);
	case QtNodes::NodeRole::Caption:
		return nodeCaption(nodeId);
	case QtNodes::NodeRole::Style:
	{
		QtNodes::NodeStyle style = QtNodes::StyleCollection::nodeStyle();
		const QColor hdr = nodeHeaderColor(nodeId);
		style.GradientColor0 = hdr;
		style.GradientColor1 = QColor(52, 53, 56);
		style.GradientColor2 = QColor(48, 49, 52);
		style.GradientColor3 = QColor(44, 45, 48);
		style.NormalBoundaryColor = hdr.lighter(135);
		return style.toJson().toVariantMap();
	}
	case QtNodes::NodeRole::InternalData:
		return saveNode(nodeId).toVariantMap();
	case QtNodes::NodeRole::InPortCount:
		return static_cast<unsigned int>(resolvedPins(nodeId, QtNodes::PortType::In).size());
	case QtNodes::NodeRole::OutPortCount:
		return static_cast<unsigned int>(resolvedPins(nodeId, QtNodes::PortType::Out).size());
	case QtNodes::NodeRole::Widget:
		return QVariant::fromValue<QWidget *>(nullptr);
	case QtNodes::NodeRole::ValidationState:
		return QVariant::fromValue(m_validationStates.value(nodeId));
	case QtNodes::NodeRole::LabelVisible:
		return false;
	case QtNodes::NodeRole::Label:
		return desc ? desc->category : QString();
	case QtNodes::NodeRole::LabelEditable:
		return false;
	case QtNodes::NodeRole::ProcessingStatus:
		return QVariant::fromValue(QtNodes::NodeProcessingStatus::NoStatus);
	case QtNodes::NodeRole::ProgressValue:
		return QString();
	}
	return {};
}

bool BlueprintGraphModel::setNodeData(QtNodes::NodeId nodeId, QtNodes::NodeRole role, QVariant value)
{
	Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return false;

	switch (role)
	{
	case QtNodes::NodeRole::Position:
	{
		const QPointF newPos = value.toPointF();
		if (node->position == newPos)
			return true;
		ScopedUndoTransaction tx(this, QStringLiteral("Move Nodes"), UndoMergeMode::NodeMove);
		node->position = newPos;
		Q_EMIT nodePositionUpdated(nodeId);
		return true;
	}
	case QtNodes::NodeRole::Size:
		m_nodeSizes[nodeId] = value.toSize();
		return true;
	case QtNodes::NodeRole::ValidationState:
		if (value.canConvert<QtNodes::NodeValidationState>())
		{
			m_validationStates[nodeId] = value.value<QtNodes::NodeValidationState>();
			Q_EMIT nodeUpdated(nodeId);
			return true;
		}
		return false;
	default:
		return false;
	}
}

QString BlueprintGraphModel::pinDefaultDisplayText(QtNodes::NodeId nodeId, const Core::PinDescriptor &pin) const
{
	if (pin.direction != Core::PinDirection::In || pin.kind != Core::PinKind::Data)
		return {};
	if (Core::isArrayTypeId(pin.typeId))
		return {};

	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return {};

	const QJsonValue val = node->pinDefaultValues.contains(pin.id)
		? node->pinDefaultValues.value(pin.id)
		: pin.defaultValue;

	return formatCompactValuePreview(pin.typeId, val, m_types);
}

QVariant BlueprintGraphModel::portData(
	QtNodes::NodeId nodeId,
	QtNodes::PortType portType,
	QtNodes::PortIndex index,
	QtNodes::PortRole role) const
{
	const auto pinOpt = pinDescriptor(nodeId, portType, index);
	if (!pinOpt)
		return {};

	switch (role)
	{
	case QtNodes::PortRole::Data:
		return {};
	case QtNodes::PortRole::DataType:
	{
		return QVariant::fromValue(QtNodes::NodeDataType{pinOpt->typeId, m_types.displayNameForType(pinOpt->typeId)});
	}
	case QtNodes::PortRole::ConnectionPolicyRole:
		return QVariant::fromValue(pinOpt->allowMultipleConnections
			? QtNodes::ConnectionPolicy::Many
			: QtNodes::ConnectionPolicy::One);
	case QtNodes::PortRole::CaptionVisible:
		return true;
	case QtNodes::PortRole::Caption:
	{
		if (isRerouteNode(nodeId))
			return QString();
		if (pinOpt->kind == Core::PinKind::Exec && pinOpt->displayName == QStringLiteral("Exec"))
			return QString();
		QString cap = pinOpt->displayName;
		if (portType == QtNodes::PortType::Out && pinOpt->id == QStringLiteral("result"))
		{
			if (const Core::NodeInstance *ni = activeGraph().findNode(toCoreId(nodeId));
				ni && ni->descriptorId == QStringLiteral("core.flow.cast"))
			{
				cap = QStringLiteral("As %1").arg(m_types.displayNameForType(pinOpt->typeId));
			}
		}
		if (portType == QtNodes::PortType::In &&
			pinOpt->kind == Core::PinKind::Data &&
			connections(nodeId, portType, index).empty())
		{
			const QString def = pinDefaultDisplayText(nodeId, *pinOpt);
			if (!def.isEmpty())
				cap += QStringLiteral(" (%1)").arg(def);
		}
		return cap;
	}
	}
	return {};
}

bool BlueprintGraphModel::setPortData(
	QtNodes::NodeId,
	QtNodes::PortType,
	QtNodes::PortIndex,
	QVariant const &,
	QtNodes::PortRole)
{
	return false;
}

bool BlueprintGraphModel::deleteConnection(QtNodes::ConnectionId const connectionId)
{
	const auto outPin = pinDescriptor(connectionId.outNodeId, QtNodes::PortType::Out, connectionId.outPortIndex);
	const auto inPin = pinDescriptor(connectionId.inNodeId, QtNodes::PortType::In, connectionId.inPortIndex);
	if (!outPin || !inPin)
		return false;

	auto &wires = activeGraph().wires;
	const auto it = std::find_if(wires.begin(), wires.end(), [&](const Core::Wire &w) {
		return w.fromNodeId == toCoreId(connectionId.outNodeId) &&
			w.fromPinId == outPin->id &&
			w.toNodeId == toCoreId(connectionId.inNodeId) &&
			w.toPinId == inPin->id;
	});
	if (it == wires.end())
		return false;

	ScopedUndoTransaction tx(this, QStringLiteral("Disconnect"));
	wires.erase(it);
	Q_EMIT connectionDeleted(connectionId);

	auto maybeResetReroute = [&](QtNodes::NodeId nid) {
		Core::NodeInstance *node = activeGraph().findNode(toCoreId(nid));
		if (node && node->descriptorId == QStringLiteral("core.reroute.data") && allConnectionIds(nid).empty())
		{
			node->properties[QStringLiteral("typeId")] = QStringLiteral("core.wildcard");
			Q_EMIT nodeUpdated(nid);
		}
	};
	auto maybeResetArrayNode = [&](QtNodes::NodeId nid) {
		Core::NodeInstance *node = activeGraph().findNode(toCoreId(nid));
		if (!node || !Core::isGenericArrayNodeId(node->descriptorId) ||
			node->descriptorId == QStringLiteral("core.array.make"))
		{
			return;
		}
		if (node->properties.value(QStringLiteral("elementTypeId")).toString().trimmed().isEmpty())
			return;
		const quint64 cid = toCoreId(nid);
		const bool hasTypedWire = std::any_of(activeGraph().wires.begin(), activeGraph().wires.end(), [&](const Core::Wire &w) {
			auto isTypedPin = [](const QString &pinId) {
				return pinId == QStringLiteral("array") ||
					pinId == QStringLiteral("item") ||
					pinId == QStringLiteral("element") ||
					pinId.startsWith(QStringLiteral("elem_"));
			};
			return (w.fromNodeId == cid && isTypedPin(w.fromPinId)) ||
				(w.toNodeId == cid && isTypedPin(w.toPinId));
		});
		if (!hasTypedWire)
		{
			node->properties[QStringLiteral("elementTypeId")] = QString();
			Q_EMIT nodeUpdated(nid);
		}
	};
	maybeResetReroute(connectionId.outNodeId);
	maybeResetArrayNode(connectionId.outNodeId);
	Q_EMIT nodeUpdated(connectionId.inNodeId);
	maybeResetReroute(connectionId.inNodeId);
	maybeResetArrayNode(connectionId.inNodeId);
	return true;
}

bool BlueprintGraphModel::deleteNode(QtNodes::NodeId const nodeId)
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node || node->descriptorId == QStringLiteral("core.func.entry"))
		return false;

	ScopedUndoTransaction tx(this, QStringLiteral("Delete Node"));
	const auto conns = allConnectionIds(nodeId);
	for (const auto &cid : conns)
		deleteConnection(cid);

	if (!activeGraph().removeNode(toCoreId(nodeId)))
		return false;

	m_nodeSizes.remove(nodeId);
	m_validationStates.remove(nodeId);
	Q_EMIT nodeDeleted(nodeId);
	return true;
}

QJsonObject BlueprintGraphModel::saveNode(QtNodes::NodeId const nodeId) const
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return {};

	QJsonObject obj;
	obj[QStringLiteral("id")] = static_cast<qint64>(node->id);
	obj[QStringLiteral("descriptorId")] = node->descriptorId;

	QJsonObject posObj;
	posObj[QStringLiteral("x")] = node->position.x();
	posObj[QStringLiteral("y")] = node->position.y();
	obj[QStringLiteral("position")] = posObj;

	if (!node->properties.isEmpty())
		obj[QStringLiteral("properties")] = node->properties;

	if (!node->pinDefaultValues.isEmpty())
	{
		QJsonObject defs;
		for (auto it = node->pinDefaultValues.cbegin(); it != node->pinDefaultValues.cend(); ++it)
			defs[it.key()] = it.value();
		obj[QStringLiteral("pinDefaultValues")] = defs;
	}
	return obj;
}

void BlueprintGraphModel::loadNode(QJsonObject const &nodeJson)
{
	Core::NodeInstance node;
	node.id = static_cast<quint64>(nodeJson.value(QStringLiteral("id")).toInteger(0));
	node.descriptorId = nodeJson.value(QStringLiteral("descriptorId")).toString();
	if (node.descriptorId.isEmpty())
		return;

	const QJsonObject posObj = nodeJson.value(QStringLiteral("position")).toObject();
	node.position = QPointF(posObj.value(QStringLiteral("x")).toDouble(0.0), posObj.value(QStringLiteral("y")).toDouble(0.0));
	node.properties = nodeJson.value(QStringLiteral("properties")).toObject();

	const QJsonObject defs = nodeJson.value(QStringLiteral("pinDefaultValues")).toObject();
	for (auto it = defs.constBegin(); it != defs.constEnd(); ++it)
		node.pinDefaultValues.insert(it.key(), it.value());

	ScopedUndoTransaction tx(this, QStringLiteral("Add Node"));
	const quint64 restoredId = activeGraph().restoreNode(std::move(node));
	const QtNodes::NodeId qid = toQtNodeId(restoredId);
	Q_EMIT nodeCreated(qid);
	Q_EMIT nodePositionUpdated(qid);
}

void BlueprintGraphModel::setNodeProperty(QtNodes::NodeId nodeId, const QString &key, const QJsonValue &val)
{
	Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return;

	ScopedUndoTransaction tx(this, QStringLiteral("Edit Node Property"));

	struct PinSig
	{
		QString id;
		QString displayName;
		QString typeId;
		Core::PinKind kind;
		bool operator==(const PinSig &o) const
		{
			return id == o.id && displayName == o.displayName && typeId == o.typeId && kind == o.kind;
		}
	};
	auto snapshot = [this, nodeId](QtNodes::PortType pt) {
		std::vector<PinSig> out;
		for (const Core::PinDescriptor &p : resolvedPins(nodeId, pt))
			out.push_back({p.id, p.displayName, p.typeId, p.kind});
		return out;
	};
	const auto oldIn = snapshot(QtNodes::PortType::In);
	const auto oldOut = snapshot(QtNodes::PortType::Out);

	const bool isVarChange = (key == QStringLiteral("variableId"));
	if (isVarChange)
	{
		const auto oldConns = allConnectionIds(nodeId);
		for (const auto &cid : oldConns)
			deleteConnection(cid);
	}

	node->properties[key] = val;
	if (node->descriptorId == QStringLiteral("core.flow.switch_enum") && key == QStringLiteral("enumTypeId"))
	{
		const Core::TypeDescriptor *td = m_types.findType(val.toString());
		QJsonArray seedCases;
		if (td)
		{
			for (int i = 0; i < td->enumValues.size() && i < 8; ++i)
				seedCases.append(td->enumValues[i]);
		}
		node->properties[QStringLiteral("cases")] = seedCases;
	}

	const auto newIn = snapshot(QtNodes::PortType::In);
	const auto newOut = snapshot(QtNodes::PortType::Out);
	if (newIn != oldIn || newOut != oldOut)
	{
		pruneInvalidWiresInGraph(activeGraph());
		m_nodeSizes.clear();
		m_validationStates.clear();
		Q_EMIT aboutToRebuildNodePorts(nodeId);
		Q_EMIT modelReset();
		reapplyActiveGraphDiagnostics();
		return;
	}

	Q_EMIT nodeUpdated(nodeId);
}

void BlueprintGraphModel::removeSwitchCaseAt(QtNodes::NodeId nodeId, int caseIndex)
{
	Core::FunctionGraph &g = activeGraph();
	Core::NodeInstance *node = g.findNode(toCoreId(nodeId));
	if (!node)
		return;

	QJsonArray cases = node->properties.value(QStringLiteral("cases")).toArray();
	if (caseIndex < 0 || caseIndex >= cases.size())
		return;

	ScopedUndoTransaction tx(this, QStringLiteral("Remove Switch Case"));
	cases.removeAt(caseIndex);
	node->properties[QStringLiteral("cases")] = cases;

	const QString removedPin = QStringLiteral("case_%1").arg(caseIndex);
	g.wires.erase(
		std::remove_if(g.wires.begin(), g.wires.end(), [&](const Core::Wire &w) {
			return w.fromNodeId == node->id && w.fromPinId == removedPin;
		}),
		g.wires.end());

	for (Core::Wire &w : g.wires)
	{
		if (w.fromNodeId == node->id && w.fromPinId.startsWith(QStringLiteral("case_")))
		{
			bool ok = false;
			const int idx = w.fromPinId.mid(5).toInt(&ok);
			if (ok && idx > caseIndex)
				w.fromPinId = QStringLiteral("case_%1").arg(idx - 1);
		}
	}

	pruneInvalidWiresInGraph(g);
	m_nodeSizes.clear();
	m_validationStates.clear();
	Q_EMIT aboutToRebuildNodePorts(nodeId);
	Q_EMIT modelReset();
	reapplyActiveGraphDiagnostics();
}

void BlueprintGraphModel::setPinDefaultValue(QtNodes::NodeId nodeId, const QString &pinId, const QJsonValue &val)
{
	Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return;

	ScopedUndoTransaction tx(
		this,
		QStringLiteral("Edit Pin Default"),
		UndoMergeMode::InspectorEdit,
		QStringLiteral("pin:%1:%2").arg(nodeId).arg(pinId));
	if (val.isUndefined() || val.isNull())
		node->pinDefaultValues.remove(pinId);
	else
		node->pinDefaultValues.insert(pinId, val);

	Q_EMIT nodeUpdated(nodeId);
}

QString BlueprintGraphModel::addVariable(Core::VariableDecl decl)
{
	if (decl.id.isEmpty())
		decl.id = QStringLiteral("var_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
	if (decl.name.isEmpty())
		decl.name = QStringLiteral("newVar");
	if (decl.typeId.isEmpty())
		decl.typeId = QStringLiteral("core.float");

	// Ensure unique variable name
	QString baseName = decl.name;
	int suffix = 1;
	while (m_doc.findVariable(decl.name) != nullptr)
		decl.name = QStringLiteral("%1_%2").arg(baseName).arg(suffix++);

	ScopedUndoTransaction tx(this, QStringLiteral("Add Variable"));
	m_doc.variables.push_back(decl);
	Q_EMIT variablesChanged();
	return decl.id;
}

bool BlueprintGraphModel::updateVariable(const QString &varId, const Core::VariableDecl &updated)
{
	for (Core::VariableDecl &v : m_doc.variables)
	{
		if (v.id == varId)
		{
			const bool typeChanged = (v.typeId != updated.typeId);
			ScopedUndoTransaction tx(
				this,
				QStringLiteral("Edit Variable"),
				typeChanged ? UndoMergeMode::None : UndoMergeMode::InspectorEdit,
				typeChanged ? QString() : QStringLiteral("var:%1").arg(varId));
			v = updated;
			v.id = varId;

			const QString activeId = activeGraphId();
			for (Core::FunctionGraph &g : m_doc.graphs)
			{
				const bool isActive = (g.id == activeId);
				if (typeChanged)
				{
					g.wires.erase(
						std::remove_if(g.wires.begin(), g.wires.end(), [&](const Core::Wire &w) {
							const Core::NodeInstance *fn = g.findNode(w.fromNodeId);
							const Core::NodeInstance *tn = g.findNode(w.toNodeId);
							const bool fromVar = fn &&
								(fn->descriptorId == QStringLiteral("core.var.get") || fn->descriptorId == QStringLiteral("core.var.set")) &&
								fn->properties.value(QStringLiteral("variableId")).toString() == varId &&
								w.fromPinId == QStringLiteral("value");
							const bool toVar = tn &&
								tn->descriptorId == QStringLiteral("core.var.set") &&
								tn->properties.value(QStringLiteral("variableId")).toString() == varId &&
								w.toPinId == QStringLiteral("value");
							return fromVar || toVar;
						}),
						g.wires.end());
				}

				if (isActive)
				{
					if (typeChanged)
						Q_EMIT modelReset();
					for (const Core::NodeInstance &n : g.nodes)
					{
						if ((n.descriptorId == QStringLiteral("core.var.get") ||
								n.descriptorId == QStringLiteral("core.var.set")) &&
							n.properties.value(QStringLiteral("variableId")).toString() == varId)
						{
							Q_EMIT nodeUpdated(toQtNodeId(n.id));
						}
					}
				}
			}

			Q_EMIT variablesChanged();
			return true;
		}
	}
	return false;
}

bool BlueprintGraphModel::removeVariable(const QString &varId)
{
	const auto it = std::find_if(m_doc.variables.begin(), m_doc.variables.end(), [&](const Core::VariableDecl &v) {
		return v.id == varId;
	});
	if (it == m_doc.variables.end())
		return false;

	ScopedUndoTransaction tx(this, QStringLiteral("Delete Variable"));
	m_doc.variables.erase(it);
	for (const Core::NodeInstance &n : activeGraph().nodes)
	{
		if ((n.descriptorId == QStringLiteral("core.var.get") ||
				n.descriptorId == QStringLiteral("core.var.set")) &&
			n.properties.value(QStringLiteral("variableId")).toString() == varId)
		{
			Q_EMIT nodeUpdated(toQtNodeId(n.id));
		}
	}

	Q_EMIT variablesChanged();
	return true;
}

QString BlueprintGraphModel::addEventDispatcher(Core::EventDispatcherDecl decl)
{
	if (decl.id.isEmpty())
		decl.id = QStringLiteral("disp_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
	if (decl.name.isEmpty())
		decl.name = QStringLiteral("OnCustomDispatcher");

	QString baseName = decl.name;
	int suffix = 1;
	while (m_doc.findEventDispatcher(decl.name) != nullptr)
		decl.name = QStringLiteral("%1_%2").arg(baseName).arg(suffix++);

	ScopedUndoTransaction tx(this, QStringLiteral("Add Event Dispatcher"));
	m_doc.eventDispatchers.push_back(decl);
	Q_EMIT eventDispatchersChanged();
	return decl.id;
}

bool BlueprintGraphModel::updateEventDispatcher(const QString &dispatcherId, const Core::EventDispatcherDecl &updated)
{
	for (Core::EventDispatcherDecl &d : m_doc.eventDispatchers)
	{
		if (d.id != dispatcherId)
			continue;

		ScopedUndoTransaction tx(this, QStringLiteral("Edit Event Dispatcher"));

		auto paramsDiffer = [](const std::vector<Core::FunctionParam> &a, const std::vector<Core::FunctionParam> &b) {
			if (a.size() != b.size())
				return true;
			for (size_t i = 0; i < a.size(); ++i)
			{
				if (a[i].id != b[i].id || a[i].typeId != b[i].typeId)
					return true;
			}
			return false;
		};
		const bool portsChanged = paramsDiffer(d.params, updated.params);

		d = updated;
		d.id = dispatcherId;

		const QString activeId = activeGraphId();
		for (Core::FunctionGraph &g : m_doc.graphs)
		{
			const size_t beforeWires = g.wires.size();
			pruneInvalidWiresInGraph(g);
			if (g.id == activeId)
			{
				if (portsChanged || g.wires.size() != beforeWires)
				{
					m_nodeSizes.clear();
					m_validationStates.clear();
					Q_EMIT modelReset();
					reapplyActiveGraphDiagnostics();
				}
				else
				{
					for (const Core::NodeInstance &n : g.nodes)
					{
						if ((n.descriptorId == QStringLiteral("core.event.call_dispatcher") ||
								n.descriptorId == QStringLiteral("core.event.bind_dispatcher")) &&
							n.properties.value(QStringLiteral("dispatcherId")).toString() == dispatcherId)
						{
							Q_EMIT nodeUpdated(toQtNodeId(n.id));
						}
					}
				}
			}
		}

		Q_EMIT eventDispatchersChanged();
		return true;
	}
	return false;
}

bool BlueprintGraphModel::removeEventDispatcher(const QString &dispatcherId)
{
	const auto it = std::find_if(m_doc.eventDispatchers.begin(), m_doc.eventDispatchers.end(), [&](const Core::EventDispatcherDecl &d) {
		return d.id == dispatcherId;
	});
	if (it == m_doc.eventDispatchers.end())
		return false;

	ScopedUndoTransaction tx(this, QStringLiteral("Delete Event Dispatcher"));
	m_doc.eventDispatchers.erase(it);
	for (Core::FunctionGraph &g : m_doc.graphs)
	{
		pruneInvalidWiresInGraph(g);
		if (g.id == activeGraphId())
		{
			m_nodeSizes.clear();
			m_validationStates.clear();
			Q_EMIT modelReset();
			reapplyActiveGraphDiagnostics();
		}
	}

	Q_EMIT eventDispatchersChanged();
	return true;
}

void BlueprintGraphModel::pruneInvalidWiresInGraph(
	Core::FunctionGraph &graph,
	const QString &onlyTouchingNodeDescId,
	const QString &onlyMatchingGraphId)
{
	auto findPin = [](const std::vector<Core::PinDescriptor> &pins, const QString &pinId, Core::PinDirection dir) -> const Core::PinDescriptor * {
		for (const Core::PinDescriptor &p : pins)
		{
			if (p.direction == dir && p.id == pinId)
				return &p;
		}
		return nullptr;
	};

	graph.wires.erase(
		std::remove_if(graph.wires.begin(), graph.wires.end(), [&](const Core::Wire &w) {
			const Core::NodeInstance *fromNode = graph.findNode(w.fromNodeId);
			const Core::NodeInstance *toNode = graph.findNode(w.toNodeId);
			if (!fromNode || !toNode)
				return true;

			if (!onlyTouchingNodeDescId.isEmpty())
			{
				const bool fromMatches = (fromNode->descriptorId == onlyTouchingNodeDescId) &&
					(onlyMatchingGraphId.isEmpty() || fromNode->properties.value(QStringLiteral("graphId")).toString() == onlyMatchingGraphId);
				const bool toMatches = (toNode->descriptorId == onlyTouchingNodeDescId) &&
					(onlyMatchingGraphId.isEmpty() || toNode->properties.value(QStringLiteral("graphId")).toString() == onlyMatchingGraphId);
				if (!fromMatches && !toMatches)
					return false;
			}

			const auto fromPins = m_doc.resolveNodePins(*fromNode, m_catalog, &graph);
			const auto toPins = m_doc.resolveNodePins(*toNode, m_catalog, &graph);
			const Core::PinDescriptor *fp = findPin(fromPins, w.fromPinId, Core::PinDirection::Out);
			const Core::PinDescriptor *tp = findPin(toPins, w.toPinId, Core::PinDirection::In);
			if (!fp || !tp)
				return true;
			return !m_types.canConnect(fp->typeId, tp->typeId);
		}),
		graph.wires.end());
}

QString BlueprintGraphModel::addFunctionGraph(const QString &baseName)
{
	QString cleanBase = baseName.trimmed().isEmpty() ? QStringLiteral("NewFunction") : baseName.trimmed();
	QString candidate = cleanBase;
	int suffix = 1;
	while (m_doc.findGraph(candidate) != nullptr)
		candidate = QStringLiteral("%1_%2").arg(cleanBase).arg(suffix++);

	Core::FunctionGraph fg;
	fg.id = QStringLiteral("func_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
	fg.name = candidate;
	fg.isEventGraph = false;
	fg.isPure = false;
	fg.accessModifier = QStringLiteral("private");
	fg.addNode(QStringLiteral("core.func.entry"), QPointF(-240.0, 0.0));
	fg.addNode(QStringLiteral("core.func.return"), QPointF(240.0, 0.0));

	const QString newId = fg.id;
	ScopedUndoTransaction tx(this, QStringLiteral("Add Function"));
	m_doc.graphs.push_back(std::move(fg));
	Q_EMIT graphsChanged();
	return newId;
}

bool BlueprintGraphModel::updateFunctionGraph(const QString &graphId, const Core::FunctionGraph &updatedSignature)
{
	Core::FunctionGraph *target = m_doc.findGraph(graphId);
	if (!target || target->isEventGraph)
		return false;

	ScopedUndoTransaction tx(this, QStringLiteral("Edit Function"));

	auto paramsDiffer = [](const std::vector<Core::FunctionParam> &a, const std::vector<Core::FunctionParam> &b) {
		if (a.size() != b.size())
			return true;
		for (size_t i = 0; i < a.size(); ++i)
		{
			if (a[i].id != b[i].id || a[i].typeId != b[i].typeId)
				return true;
		}
		return false;
	};
	const bool signaturePortsChanged = (target->isPure != updatedSignature.isPure) ||
		paramsDiffer(target->inputs, updatedSignature.inputs) ||
		paramsDiffer(target->outputs, updatedSignature.outputs);

	target->name = updatedSignature.name.trimmed().isEmpty() ? target->name : updatedSignature.name.trimmed();
	target->accessModifier = updatedSignature.accessModifier;
	target->isPure = updatedSignature.isPure;
	target->inputs = updatedSignature.inputs;
	target->outputs = updatedSignature.outputs;

	const QString activeId = activeGraphId();
	for (Core::FunctionGraph &g : m_doc.graphs)
	{
		if (g.id == graphId)
		{
			const size_t beforeWires = g.wires.size();
			pruneInvalidWiresInGraph(g);
			if (g.id == activeId)
			{
				if (signaturePortsChanged || g.wires.size() != beforeWires)
				{
					m_nodeSizes.clear();
					m_validationStates.clear();
					Q_EMIT modelReset();
					reapplyActiveGraphDiagnostics();
				}
				else
				{
					for (const Core::NodeInstance &n : g.nodes)
					{
						if (n.descriptorId == QStringLiteral("core.func.entry") ||
							n.descriptorId == QStringLiteral("core.func.return") ||
							(n.descriptorId == QStringLiteral("core.func.call") &&
								n.properties.value(QStringLiteral("graphId")).toString() == graphId))
						{
							Q_EMIT nodeUpdated(toQtNodeId(n.id));
						}
					}
				}
			}
		}
		else
		{
			const size_t beforeWires = g.wires.size();
			pruneInvalidWiresInGraph(g, QStringLiteral("core.func.call"), graphId);
			if (g.id == activeId)
			{
				if (signaturePortsChanged || g.wires.size() != beforeWires)
				{
					m_nodeSizes.clear();
					m_validationStates.clear();
					Q_EMIT modelReset();
					reapplyActiveGraphDiagnostics();
				}
				else
				{
					for (const Core::NodeInstance &n : g.nodes)
					{
						if (n.descriptorId == QStringLiteral("core.func.call") &&
							n.properties.value(QStringLiteral("graphId")).toString() == graphId)
						{
							Q_EMIT nodeUpdated(toQtNodeId(n.id));
						}
					}
				}
			}
		}
	}

	Q_EMIT graphsChanged();
	return true;
}

bool BlueprintGraphModel::removeFunctionGraph(const QString &graphId)
{
	const auto it = std::find_if(m_doc.graphs.begin(), m_doc.graphs.end(), [&](const Core::FunctionGraph &g) {
		return g.id == graphId && !g.isEventGraph;
	});
	if (it == m_doc.graphs.end())
		return false;

	ScopedUndoTransaction tx(this, QStringLiteral("Delete Function"));
	m_doc.graphs.erase(it);

	if (m_activeGraphId == graphId)
	{
		m_activeGraphId = m_doc.eventGraph().id;
		m_nodeSizes.clear();
		m_validationStates.clear();
		Q_EMIT modelReset();
		reapplyActiveGraphDiagnostics();
		Q_EMIT activeGraphChanged(m_activeGraphId);
	}
	else
	{
		for (const Core::NodeInstance &n : activeGraph().nodes)
		{
			if (n.descriptorId == QStringLiteral("core.func.call") &&
				n.properties.value(QStringLiteral("graphId")).toString() == graphId)
			{
				Q_EMIT nodeUpdated(toQtNodeId(n.id));
			}
		}
	}

	Q_EMIT graphsChanged();
	return true;
}

quint64 BlueprintGraphModel::addCommentBox(
	const QString &title,
	const QPointF &pos,
	const QSizeF &size,
	const QString &colorHex)
{
	ScopedUndoTransaction tx(this, QStringLiteral("Add Comment"));
	Core::FunctionGraph &g = activeGraph();
	Core::CommentBox box;
	box.id = g.allocateId();
	box.title = title.trimmed().isEmpty() ? QStringLiteral("Comment") : title.trimmed();
	box.position = pos;
	box.size = QSizeF(std::max(160.0, size.width()), std::max(100.0, size.height()));
	box.colorHex = colorHex.isEmpty() ? QStringLiteral("#3B4A62") : colorHex;
	g.comments.push_back(box);
	Q_EMIT commentsChanged();
	return box.id;
}

bool BlueprintGraphModel::updateCommentBox(
	quint64 commentId,
	const QString &title,
	const QPointF &pos,
	const QSizeF &size,
	const QString &colorHex)
{
	for (Core::CommentBox &c : activeGraph().comments)
	{
		if (c.id == commentId)
		{
			ScopedUndoTransaction tx(
				this,
				QStringLiteral("Edit Comment"),
				UndoMergeMode::InspectorEdit,
				QStringLiteral("comment:%1").arg(commentId));
			c.title = title.trimmed().isEmpty() ? c.title : title.trimmed();
			c.position = pos;
			c.size = QSizeF(std::max(160.0, size.width()), std::max(100.0, size.height()));
			if (!colorHex.isEmpty())
				c.colorHex = colorHex;
			Q_EMIT commentBoxUpdated(commentId);
			return true;
		}
	}
	return false;
}

bool BlueprintGraphModel::removeCommentBox(quint64 commentId)
{
	auto &comments = activeGraph().comments;
	const auto it = std::find_if(comments.begin(), comments.end(), [commentId](const Core::CommentBox &c) {
		return c.id == commentId;
	});
	if (it == comments.end())
		return false;
	ScopedUndoTransaction tx(this, QStringLiteral("Delete Comment"));
	comments.erase(it);
	Q_EMIT commentsChanged();
	return true;
}

const Core::CommentBox *BlueprintGraphModel::findCommentBox(quint64 commentId) const
{
	for (const Core::CommentBox &c : activeGraph().comments)
	{
		if (c.id == commentId)
			return &c;
	}
	return nullptr;
}

void BlueprintGraphModel::setClassSettings(
	const QString &className,
	const QString &namespaceName,
	const QString &baseClass,
	const QString &outputDirectory)
{
	ScopedUndoTransaction tx(this, QStringLiteral("Edit Class Settings"));
	if (!className.trimmed().isEmpty())
		m_doc.className = className.trimmed();
	m_doc.namespaceName = namespaceName.trimmed();
	m_doc.baseClass = baseClass.trimmed().isEmpty() ? QStringLiteral("Component") : baseClass.trimmed();

	QString cleanOut = outputDirectory.trimmed();
	cleanOut.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (cleanOut.startsWith(QLatin1Char('/')))
		cleanOut.remove(0, 1);
	while (cleanOut.endsWith(QLatin1Char('/')))
		cleanOut.chop(1);
	m_doc.outputDirectory = cleanOut;

	Q_EMIT documentMetaChanged();
}

void BlueprintGraphModel::setPropertyGuid(const QString &guid)
{
	const QString trimmed = guid.trimmed();
	if (m_doc.propertyGuid == trimmed)
		return;
	m_doc.propertyGuid = trimmed;
	Q_EMIT documentMetaChanged();
}

void BlueprintGraphModel::reapplyActiveGraphDiagnostics()
{
	const QString curGraphId = activeGraphId();
	for (const Codegen::CompileDiagnostic &d : m_lastDiagnostics)
	{
		if (d.nodeId == 0)
			continue;
		if (!d.graphId.isEmpty() && d.graphId != curGraphId)
			continue;
		const QtNodes::NodeId qid = toQtNodeId(d.nodeId);
		if (!nodeExists(qid))
			continue;
		const auto state = (d.severity == Codegen::DiagnosticSeverity::Error)
			? QtNodes::NodeValidationState::State::Error
			: QtNodes::NodeValidationState::State::Warning;
		m_validationStates[qid] = QtNodes::NodeValidationState{state, d.message};
		Q_EMIT nodeUpdated(qid);
	}
}

void BlueprintGraphModel::applyCompileDiagnostics(const std::vector<Codegen::CompileDiagnostic> &diagnostics)
{
	clearCompileDiagnostics();
	m_lastDiagnostics = diagnostics;
	reapplyActiveGraphDiagnostics();
}

void BlueprintGraphModel::clearCompileDiagnostics()
{
	m_lastDiagnostics.clear();
	const auto prevIds = m_validationStates.keys();
	m_validationStates.clear();
	for (QtNodes::NodeId id : prevIds)
	{
		if (nodeExists(id))
			Q_EMIT nodeUpdated(id);
	}
}

void BlueprintGraphModel::loadDocument(Core::BlueprintDocument doc)
{
	m_txDepth = 0;
	m_txActive = false;
	m_undoStack.clear();
	breakUndoMerge();

	m_nodeSizes.clear();
	m_validationStates.clear();
	m_lastDiagnostics.clear();
	m_nodeTraceTimes.clear();
	m_wireTraceTimes.clear();
	m_pausedGraphId.clear();
	m_pausedNodeId = 0;
	m_doc = std::move(doc);
	m_activeGraphId = m_doc.eventGraph().id;
	Q_EMIT modelReset();
	Q_EMIT variablesChanged();
	Q_EMIT eventDispatchersChanged();
	Q_EMIT graphsChanged();
	Q_EMIT activeGraphChanged(m_activeGraphId);
	Q_EMIT documentMetaChanged();
	Q_EMIT breakpointsChanged();
}

bool BlueprintGraphModel::canHaveBreakpoint(QtNodes::NodeId nodeId) const
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return false;
	if (node->descriptorId == QStringLiteral("core.func.entry"))
		return true;
	const auto pins = m_doc.resolveNodePins(*node, m_catalog, &activeGraph());
	for (const Core::PinDescriptor &p : pins)
	{
		if (p.kind == Core::PinKind::Exec)
			return true;
	}
	return false;
}

bool BlueprintGraphModel::hasBreakpoint(QtNodes::NodeId nodeId) const
{
	const Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	return node && node->properties.value(QStringLiteral("breakpoint")).toBool(false);
}

void BlueprintGraphModel::toggleBreakpoint(QtNodes::NodeId nodeId)
{
	if (!canHaveBreakpoint(nodeId))
		return;
	Core::NodeInstance *node = activeGraph().findNode(toCoreId(nodeId));
	if (!node)
		return;

	ScopedUndoTransaction tx(this, QStringLiteral("Toggle Breakpoint"));
	const bool next = !node->properties.value(QStringLiteral("breakpoint")).toBool(false);
	if (next)
		node->properties.insert(QStringLiteral("breakpoint"), true);
	else
		node->properties.remove(QStringLiteral("breakpoint"));
	Q_EMIT nodeUpdated(nodeId);
	Q_EMIT breakpointsChanged();
}

void BlueprintGraphModel::clearAllBreakpoints()
{
	bool anyFound = false;
	for (const Core::FunctionGraph &g : m_doc.graphs)
	{
		for (const Core::NodeInstance &n : g.nodes)
		{
			if (n.properties.value(QStringLiteral("breakpoint")).toBool(false))
			{
				anyFound = true;
				break;
			}
		}
		if (anyFound)
			break;
	}
	if (!anyFound)
		return;

	ScopedUndoTransaction tx(this, QStringLiteral("Clear Breakpoints"));
	std::vector<QtNodes::NodeId> activeUpdated;
	for (Core::FunctionGraph &g : m_doc.graphs)
	{
		for (Core::NodeInstance &n : g.nodes)
		{
			if (n.properties.contains(QStringLiteral("breakpoint")))
			{
				n.properties.remove(QStringLiteral("breakpoint"));
				if (g.id == m_activeGraphId)
					activeUpdated.push_back(toQtNodeId(n.id));
			}
		}
	}
	for (QtNodes::NodeId nid : activeUpdated)
		Q_EMIT nodeUpdated(nid);
	Q_EMIT breakpointsChanged();
}

QStringList BlueprintGraphModel::allBreakpointKeys() const
{
	QStringList keys;
	for (const Core::FunctionGraph &g : m_doc.graphs)
	{
		for (const Core::NodeInstance &n : g.nodes)
		{
			if (n.properties.value(QStringLiteral("breakpoint")).toBool(false))
				keys << QStringLiteral("%1:%2").arg(g.id).arg(n.id);
		}
	}
	return keys;
}

void BlueprintGraphModel::recordExecutionTrace(
	const QString &graphId,
	quint64 fromNodeId,
	const QString &fromPinId,
	quint64 toNodeId,
	const QString &toPinId)
{
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	if (toNodeId != 0)
		m_nodeTraceTimes.insert(QStringLiteral("%1:%2").arg(graphId).arg(toNodeId), nowMs);
	if (fromNodeId != 0 && toNodeId != 0 && !fromPinId.isEmpty() && !toPinId.isEmpty())
	{
		const QString wireKey = QStringLiteral("%1:%2:%3->%4:%5")
			.arg(graphId)
			.arg(fromNodeId)
			.arg(fromPinId)
			.arg(toNodeId)
			.arg(toPinId);
		m_wireTraceTimes.insert(wireKey, nowMs);
	}
}

void BlueprintGraphModel::setPausedNode(const QString &graphId, quint64 nodeId)
{
	m_pausedGraphId = graphId;
	m_pausedNodeId = nodeId;
	if (!graphId.isEmpty() && nodeId != 0)
		m_nodeTraceTimes.insert(QStringLiteral("%1:%2").arg(graphId).arg(nodeId), QDateTime::currentMSecsSinceEpoch());
}

void BlueprintGraphModel::clearDebugTraceState()
{
	m_nodeTraceTimes.clear();
	m_wireTraceTimes.clear();
	m_pausedGraphId.clear();
	m_pausedNodeId = 0;
}

double BlueprintGraphModel::nodeTraceHeat(QtNodes::NodeId nodeId) const
{
	const quint64 cid = toCoreId(nodeId);
	if (m_pausedNodeId != 0 && m_pausedNodeId == cid && m_pausedGraphId == m_activeGraphId)
		return 1.0;

	const QString key = QStringLiteral("%1:%2").arg(m_activeGraphId).arg(cid);
	const auto it = m_nodeTraceTimes.constFind(key);
	if (it == m_nodeTraceTimes.constEnd())
		return 0.0;

	constexpr double kFadeMs = 900.0;
	const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - it.value();
	if (elapsed < 0)
		return 1.0;
	if (elapsed >= static_cast<qint64>(kFadeMs))
		return 0.0;
	return 1.0 - (static_cast<double>(elapsed) / kFadeMs);
}

double BlueprintGraphModel::connectionTraceHeat(QtNodes::ConnectionId const &cid) const
{
	if (m_wireTraceTimes.isEmpty())
		return 0.0;

	const auto outPin = pinDescriptor(cid.outNodeId, QtNodes::PortType::Out, cid.outPortIndex);
	const auto inPin = pinDescriptor(cid.inNodeId, QtNodes::PortType::In, cid.inPortIndex);
	if (!outPin || !inPin)
		return 0.0;

	const QString wireKey = QStringLiteral("%1:%2:%3->%4:%5")
		.arg(m_activeGraphId)
		.arg(toCoreId(cid.outNodeId))
		.arg(outPin->id)
		.arg(toCoreId(cid.inNodeId))
		.arg(inPin->id);
	const auto it = m_wireTraceTimes.constFind(wireKey);
	if (it == m_wireTraceTimes.constEnd())
		return 0.0;

	constexpr double kFadeMs = 900.0;
	const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - it.value();
	if (elapsed < 0)
		return 1.0;
	if (elapsed >= static_cast<qint64>(kFadeMs))
		return 0.0;
	return 1.0 - (static_cast<double>(elapsed) / kFadeMs);
}

bool BlueprintGraphModel::isNodePaused(QtNodes::NodeId nodeId) const
{
	return m_pausedNodeId != 0 && m_pausedNodeId == toCoreId(nodeId) && m_pausedGraphId == m_activeGraphId;
}

bool BlueprintGraphModel::pruneExpiredTraceGlow()
{
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	constexpr qint64 kExpireMs = 950;

	for (auto it = m_nodeTraceTimes.begin(); it != m_nodeTraceTimes.end();)
	{
		if (nowMs - it.value() >= kExpireMs)
			it = m_nodeTraceTimes.erase(it);
		else
			++it;
	}
	for (auto it = m_wireTraceTimes.begin(); it != m_wireTraceTimes.end();)
	{
		if (nowMs - it.value() >= kExpireMs)
			it = m_wireTraceTimes.erase(it);
		else
			++it;
	}
	return !m_nodeTraceTimes.isEmpty() || !m_wireTraceTimes.isEmpty() || m_pausedNodeId != 0;
}

Core::PasteResult BlueprintGraphModel::pasteClipboardPayload(
	const Core::ClipboardPayload &payload,
	const QPointF &delta,
	const QString &undoLabel)
{
	ScopedUndoTransaction tx(this, undoLabel);
	Core::FunctionGraph &g = activeGraph();
	const Core::PasteResult res = Core::pasteClipboardPayload(
		m_doc,
		g,
		payload,
		m_types,
		m_catalog,
		delta);

	for (quint64 nid : res.createdNodeIds)
		Q_EMIT nodeCreated(toQtNodeId(nid));

	for (const Core::Wire &w : res.createdWires)
	{
		const QtNodes::NodeId outQt = toQtNodeId(w.fromNodeId);
		const QtNodes::NodeId inQt = toQtNodeId(w.toNodeId);
		const int outIdx = findPortIndex(outQt, QtNodes::PortType::Out, w.fromPinId);
		const int inIdx = findPortIndex(inQt, QtNodes::PortType::In, w.toPinId);
		if (outIdx >= 0 && inIdx >= 0)
		{
			Q_EMIT connectionCreated(QtNodes::ConnectionId{
				outQt,
				static_cast<QtNodes::PortIndex>(outIdx),
				inQt,
				static_cast<QtNodes::PortIndex>(inIdx)});
			Q_EMIT nodeUpdated(inQt);
		}
	}

	if (!res.createdCommentIds.empty())
		Q_EMIT commentsChanged();

	return res;
}

Core::CollapseResult BlueprintGraphModel::collapseSelectionToFunction(
	const std::vector<quint64> &selectedNodeIds,
	const std::vector<quint64> &selectedCommentIds,
	const QString &functionBaseName)
{
	ScopedUndoTransaction tx(this, QStringLiteral("Collapse to Function"));
	const Core::CollapseResult res = Core::collapseSelectionToFunction(
		m_doc,
		m_activeGraphId,
		selectedNodeIds,
		selectedCommentIds,
		functionBaseName,
		m_types,
		m_catalog);
	if (!res.ok)
		return res;

	m_nodeSizes.clear();
	m_validationStates.clear();
	Q_EMIT modelReset();
	reapplyActiveGraphDiagnostics();
	Q_EMIT commentsChanged();
	Q_EMIT graphsChanged();
	return res;
}

void BlueprintGraphModel::clearDocument()
{
	loadDocument(Core::BlueprintDocument{});
}

int BlueprintGraphModel::reloadExternalCatalogs(const QStringList &catalogDirs)
{
	m_catalogDirs = catalogDirs;
	m_types = Core::TypeRegistry::createDefault();
	m_catalog = Core::NodeCatalog();
	Core::registerCoreNodes(m_catalog);

	int loadedFiles = 0;
	for (const QString &dirPath : catalogDirs)
	{
		if (dirPath.isEmpty() || !QDir(dirPath).exists())
			continue;

		QDirIterator it(dirPath, {QStringLiteral("*.json")}, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext())
		{
			const QString filePath = it.next();
			QFile f(filePath);
			if (!f.open(QIODevice::ReadOnly))
				continue;
			QJsonParseError err{};
			const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
			if (err.error != QJsonParseError::NoError || !doc.isObject())
				continue;

			m_types.loadFromJson(doc.object());
			if (m_catalog.loadFromJson(doc.object()))
				++loadedFiles;
		}
	}

	syncStylesFromRegistry();
	Q_EMIT catalogReloaded();
	return loadedFiles;
}

void BlueprintGraphModel::syncStylesFromRegistry()
{
	// Pin and wire colors are read directly from TypeRegistry by BlueprintPainters.
}

} // namespace LogicGraph::Editor
