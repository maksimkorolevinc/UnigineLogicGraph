#pragma once

#include "../core/TypeSystem.h"

#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/Definitions>

#include <QHash>
#include <QPoint>
#include <QPointF>
#include <QPointer>

#include <vector>

namespace LogicGraph::Editor
{

class BlueprintGraphModel;
class CommentBoxGraphicsItem;

class BlueprintGraphicsScene final : public QtNodes::BasicGraphicsScene
{
	Q_OBJECT

public:
	explicit BlueprintGraphicsScene(BlueprintGraphModel &graphModel, QObject *parent = nullptr);

	QMenu *createSceneMenu(QPointF const scenePos) override;

	void showContextSensitiveMenu(
		QPointF const scenePos,
		QPoint const globalPos,
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex);

	void syncCommentBoxes();
	std::vector<quint64> selectedCommentIds() const;
	CommentBoxGraphicsItem *commentGraphicsItem(quint64 commentId) const;
	void selectCommentBox(quint64 commentId);
	void selectItems(const std::vector<QtNodes::NodeId> &nodeIds, const std::vector<quint64> &commentIds);
	void deleteSelectedCommentBoxes();
	bool isRebuildingPorts() const { return m_rebuildingPorts; }

Q_SIGNALS:
	void commentBoxSelected(quint64 commentId);
	void pasteRequested(const QPointF &scenePos);

private:
	void onAfterModelReset();
	QMenu *buildActionMenu(
		QPointF const scenePos,
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex);

	void spawnAndMaybeConnect(
		const QString &descriptorId,
		const QString &variableId,
		const QString &graphId,
		const QString &dispatcherId,
		const QPointF &scenePos,
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex,
		const Core::TypeId &fromOutType);

	BlueprintGraphModel &m_bpModel;
	QHash<quint64, QPointer<CommentBoxGraphicsItem>> m_commentItems;
	QtNodes::NodeId m_pendingReselectNodeId = QtNodes::InvalidNodeId;
	bool m_rebuildingPorts = false;
};

} // namespace LogicGraph::Editor
