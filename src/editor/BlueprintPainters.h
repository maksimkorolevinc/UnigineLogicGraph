#pragma once

#include <QtNodes/AbstractConnectionPainter>
#include <QtNodes/AbstractNodePainter>

namespace LogicGraph::Editor
{

class BlueprintNodePainter final : public QtNodes::AbstractNodePainter
{
public:
	void paint(QPainter *painter, QtNodes::NodeGraphicsObject &ngo) const override;
};

class BlueprintConnectionPainter final : public QtNodes::AbstractConnectionPainter
{
public:
	void paint(QPainter *painter, QtNodes::ConnectionGraphicsObject const &cgo) const override;
	QPainterPath getPainterStroke(QtNodes::ConnectionGraphicsObject const &cgo) const override;
};

} // namespace LogicGraph::Editor
