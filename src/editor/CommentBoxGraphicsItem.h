#pragma once

#include <QtNodes/Definitions>

#include <QColor>
#include <QGraphicsObject>
#include <QPointF>
#include <QSizeF>
#include <QString>

#include <utility>
#include <vector>

namespace LogicGraph::Editor
{

class BlueprintGraphModel;

class CommentBoxGraphicsItem final : public QGraphicsObject
{
	Q_OBJECT

public:
	CommentBoxGraphicsItem(BlueprintGraphModel &model, quint64 commentId, QGraphicsItem *parent = nullptr);
	~CommentBoxGraphicsItem() override;

	quint64 commentId() const { return m_commentId; }
	void syncFromModel();

	QRectF boundingRect() const override;
	QPainterPath shape() const override;
	void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget = nullptr) override;

Q_SIGNALS:
	void commentSelected(quint64 commentId);

protected:
	void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;

private:
	enum class DragMode
	{
		None,
		Move,
		Resize
	};

	QRectF headerRect() const;
	QRectF resizeHandleRect() const;

	BlueprintGraphModel &m_model;
	quint64 m_commentId = 0;
	QString m_title = QStringLiteral("Comment");
	QSizeF m_size{400.0, 260.0};
	QColor m_color{59, 74, 98};

	DragMode m_dragMode = DragMode::None;
	QPointF m_dragStartScenePos;
	QPointF m_initialPos;
	QSizeF m_initialSize;
	std::vector<std::pair<QtNodes::NodeId, QPointF>> m_draggedNodes;
	bool m_undoTxOpen = false;
};

} // namespace LogicGraph::Editor
