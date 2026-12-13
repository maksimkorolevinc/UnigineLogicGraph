#pragma once

#include "../codegen/ICodegenBackend.h"
#include "../core/BlueprintClipboard.h"
#include "../core/BlueprintGraph.h"
#include "../core/GraphRefactor.h"
#include "../core/NodeCatalog.h"
#include "../core/TypeSystem.h"

#include <QtNodes/AbstractGraphModel>
#include <QtNodes/Definitions>
#include <QtNodes/NodeDelegateModel>

#include <QHash>
#include <QJsonObject>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUndoStack>

#include <optional>
#include <vector>

namespace LogicGraph::Editor
{

class DocumentSnapshotCommand;

enum class UndoMergeMode
{
	None,
	NodeMove,
	InspectorEdit
};

class BlueprintGraphModel final : public QtNodes::AbstractGraphModel
{
	Q_OBJECT

public:
	explicit BlueprintGraphModel(QObject *parent = nullptr);

	QtNodes::NodeId newNodeId() override;
	std::unordered_set<QtNodes::NodeId> allNodeIds() const override;
	std::unordered_set<QtNodes::ConnectionId> allConnectionIds(QtNodes::NodeId const nodeId) const override;
	std::unordered_set<QtNodes::ConnectionId> connections(
		QtNodes::NodeId nodeId,
		QtNodes::PortType portType,
		QtNodes::PortIndex index) const override;
	bool connectionExists(QtNodes::ConnectionId const connectionId) const override;
	QtNodes::NodeId addNode(QString const nodeType = QString()) override;
	bool connectionPossible(QtNodes::ConnectionId const connectionId) const override;
	void addConnection(QtNodes::ConnectionId const connectionId) override;
	bool nodeExists(QtNodes::NodeId const nodeId) const override;
	QVariant nodeData(QtNodes::NodeId nodeId, QtNodes::NodeRole role) const override;
	bool setNodeData(QtNodes::NodeId nodeId, QtNodes::NodeRole role, QVariant value) override;
	QVariant portData(
		QtNodes::NodeId nodeId,
		QtNodes::PortType portType,
		QtNodes::PortIndex index,
		QtNodes::PortRole role) const override;
	bool setPortData(
		QtNodes::NodeId nodeId,
		QtNodes::PortType portType,
		QtNodes::PortIndex index,
		QVariant const &value,
		QtNodes::PortRole role = QtNodes::PortRole::Data) override;
	bool deleteConnection(QtNodes::ConnectionId const connectionId) override;
	bool deleteNode(QtNodes::NodeId const nodeId) override;
	QJsonObject saveNode(QtNodes::NodeId const nodeId) const override;
	void loadNode(QJsonObject const &nodeJson) override;
	bool loopsEnabled() const override { return true; }

	// Blueprint domain accessors & mutations
	const Core::TypeRegistry &types() const { return m_types; }
	const Core::NodeCatalog &catalog() const { return m_catalog; }
	const Core::BlueprintDocument &document() const { return m_doc; }
	Core::BlueprintDocument &document() { return m_doc; }

	Core::FunctionGraph &activeGraph();
	const Core::FunctionGraph &activeGraph() const;
	const QString &activeGraphId() const { return m_activeGraphId; }
	bool setActiveGraph(const QString &graphId);

	QString addFunctionGraph(const QString &baseName = QStringLiteral("NewFunction"));
	bool updateFunctionGraph(const QString &graphId, const Core::FunctionGraph &updatedSignature);
	bool removeFunctionGraph(const QString &graphId);

	QtNodes::NodeId addNodeWithProperties(
		const QString &descriptorId,
		const QPointF &pos,
		const QJsonObject &properties);
	QtNodes::NodeId insertRerouteOnConnection(QtNodes::ConnectionId const &cid, const QPointF &scenePos);
	void setNodeProperty(QtNodes::NodeId nodeId, const QString &key, const QJsonValue &val);
	void setPinDefaultValue(QtNodes::NodeId nodeId, const QString &pinId, const QJsonValue &val);
	void removeSwitchCaseAt(QtNodes::NodeId nodeId, int caseIndex);

	quint64 addCommentBox(
		const QString &title,
		const QPointF &pos,
		const QSizeF &size,
		const QString &colorHex = QStringLiteral("#3B4A62"));
	bool updateCommentBox(
		quint64 commentId,
		const QString &title,
		const QPointF &pos,
		const QSizeF &size,
		const QString &colorHex);
	bool removeCommentBox(quint64 commentId);
	const Core::CommentBox *findCommentBox(quint64 commentId) const;
	bool isRerouteNode(QtNodes::NodeId nodeId) const;

	QString addVariable(Core::VariableDecl decl);
	bool updateVariable(const QString &varId, const Core::VariableDecl &updated);
	bool removeVariable(const QString &varId);

	QString addEventDispatcher(Core::EventDispatcherDecl decl);
	bool updateEventDispatcher(const QString &dispatcherId, const Core::EventDispatcherDecl &updated);
	bool removeEventDispatcher(const QString &dispatcherId);

	void setClassSettings(
		const QString &className,
		const QString &namespaceName,
		const QString &baseClass,
		const QString &outputDirectory = QString());
	void setPropertyGuid(const QString &guid);

	bool canHaveBreakpoint(QtNodes::NodeId nodeId) const;
	bool hasBreakpoint(QtNodes::NodeId nodeId) const;
	void toggleBreakpoint(QtNodes::NodeId nodeId);
	void clearAllBreakpoints();
	QStringList allBreakpointKeys() const;

	void recordExecutionTrace(
		const QString &graphId,
		quint64 fromNodeId,
		const QString &fromPinId,
		quint64 toNodeId,
		const QString &toPinId);
	void setPausedNode(const QString &graphId, quint64 nodeId);
	void clearDebugTraceState();
	double nodeTraceHeat(QtNodes::NodeId nodeId) const;
	double connectionTraceHeat(QtNodes::ConnectionId const &cid) const;
	bool isNodePaused(QtNodes::NodeId nodeId) const;
	bool pruneExpiredTraceGlow();

	void applyCompileDiagnostics(const std::vector<Codegen::CompileDiagnostic> &diagnostics);
	void clearCompileDiagnostics();

	void loadDocument(Core::BlueprintDocument doc);
	void clearDocument();

	QUndoStack &undoStack() { return m_undoStack; }
	const QUndoStack &undoStack() const { return m_undoStack; }
	void beginUndoTransaction(
		const QString &label,
		UndoMergeMode mergeMode = UndoMergeMode::None,
		const QString &mergeTargetKey = {});
	void endUndoTransaction();
	void cancelUndoTransaction();
	void breakUndoMerge();
	void clearUndoHistory();
	void setUndoClean();
	bool isRestoringUndoSnapshot() const { return m_restoringSnapshot; }

	Core::PasteResult pasteClipboardPayload(
		const Core::ClipboardPayload &payload,
		const QPointF &delta,
		const QString &undoLabel = QStringLiteral("Paste"));

	Core::CollapseResult collapseSelectionToFunction(
		const std::vector<quint64> &selectedNodeIds,
		const std::vector<quint64> &selectedCommentIds,
		const QString &functionBaseName = QStringLiteral("CollapsedFunction"));

	int reloadExternalCatalogs(const QStringList &catalogDirs);
	const QStringList &catalogSearchDirs() const { return m_catalogDirs; }

	std::optional<Core::PinDescriptor> pinDescriptor(
		QtNodes::NodeId nodeId,
		QtNodes::PortType portType,
		QtNodes::PortIndex index) const;
	std::vector<Core::PinDescriptor> resolvedPins(QtNodes::NodeId nodeId, QtNodes::PortType portType) const;
	QString pinDefaultDisplayText(QtNodes::NodeId nodeId, const Core::PinDescriptor &pin) const;
	QString nodeCaption(QtNodes::NodeId nodeId) const;
	QColor nodeHeaderColor(QtNodes::NodeId nodeId) const;

Q_SIGNALS:
	void variablesChanged();
	void eventDispatchersChanged();
	void graphsChanged();
	void activeGraphChanged(const QString &graphId);
	void commentsChanged();
	void commentBoxUpdated(quint64 commentId);
	void documentMetaChanged();
	void catalogReloaded();
	void breakpointsChanged();
	void aboutToRebuildNodePorts(QtNodes::NodeId nodeId);

private:
	friend class DocumentSnapshotCommand;

	struct UndoSnapshot
	{
		Core::BlueprintDocument doc;
		QString activeGraphId;
	};

	void restoreUndoSnapshot(const UndoSnapshot &snapshot);
	int computeMergeKey(UndoMergeMode mode, const QString &targetKey) const;

	int findPortIndex(QtNodes::NodeId nodeId, QtNodes::PortType portType, const QString &pinId) const;
	bool wouldCreateDataCycle(QtNodes::NodeId outNodeId, QtNodes::NodeId inNodeId) const;
	void pruneInvalidWiresInGraph(Core::FunctionGraph &graph, const QString &onlyTouchingNodeDescId = {}, const QString &onlyMatchingGraphId = {});
	void reapplyActiveGraphDiagnostics();
	void syncStylesFromRegistry();

	Core::TypeRegistry m_types;
	Core::NodeCatalog m_catalog;
	Core::BlueprintDocument m_doc;
	QString m_activeGraphId = QStringLiteral("event_graph");
	QStringList m_catalogDirs;
	QHash<QtNodes::NodeId, QSize> m_nodeSizes;
	QHash<QtNodes::NodeId, QtNodes::NodeValidationState> m_validationStates;
	std::vector<Codegen::CompileDiagnostic> m_lastDiagnostics;
	QHash<QString, qint64> m_nodeTraceTimes;
	QHash<QString, qint64> m_wireTraceTimes;
	QString m_pausedGraphId;
	quint64 m_pausedNodeId = 0;

	QUndoStack m_undoStack;
	int m_txDepth = 0;
	bool m_txActive = false;
	bool m_restoringSnapshot = false;
	QString m_txLabel;
	UndoMergeMode m_txMergeMode = UndoMergeMode::None;
	QString m_txMergeTargetKey;
	UndoSnapshot m_txBefore;
	quint32 m_mergeEpoch = 1;
};

class ScopedUndoTransaction final
{
public:
	ScopedUndoTransaction(
		BlueprintGraphModel *model,
		const QString &label,
		UndoMergeMode mergeMode = UndoMergeMode::None,
		const QString &mergeTargetKey = {})
		: m_model(model)
	{
		if (m_model)
			m_model->beginUndoTransaction(label, mergeMode, mergeTargetKey);
	}

	~ScopedUndoTransaction()
	{
		if (m_model)
			m_model->endUndoTransaction();
	}

	ScopedUndoTransaction(const ScopedUndoTransaction &) = delete;
	ScopedUndoTransaction &operator=(const ScopedUndoTransaction &) = delete;

private:
	BlueprintGraphModel *m_model = nullptr;
};

} // namespace LogicGraph::Editor
