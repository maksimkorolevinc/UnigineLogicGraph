#pragma once

#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/Definitions>

#include <QPoint>
#include <QPointF>

namespace LogicGraph::Editor
{

class BlueprintGraphModel;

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

private:
	QMenu *buildActionMenu(
		QPointF const scenePos,
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex);

	void spawnAndMaybeConnect(
		const QString &descriptorId,
		const QString &variableId,
		const QString &graphId,
		const QPointF &scenePos,
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex);

	BlueprintGraphModel &m_bpModel;
};

} // namespace LogicGraph::Editor
