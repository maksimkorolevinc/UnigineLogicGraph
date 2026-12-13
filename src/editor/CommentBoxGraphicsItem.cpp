#include "CommentBoxGraphicsItem.h"
#include "BlueprintGraphModel.h"

#include <QtNodes/internal/NodeGraphicsObject.hpp>

#include <QFont>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QInputDialog>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace LogicGraph::Editor
{

namespace
{
constexpr double kHeaderHeight = 24.0;
constexpr double kResizeGripSize = 18.0;
constexpr double kMinWidth = 160.0;
constexpr double kMinHeight = 100.0;
} // namespace

CommentBoxGraphicsItem::CommentBoxGraphicsItem(
	BlueprintGraphModel &model,
	quint64 commentId,
	QGraphicsItem *parent)
	: QGraphicsObject(parent)
	, m_model(model)
	, m_commentId(commentId)
{
	setZValue(-10.0);
	setFlag(QGraphicsItem::ItemIsSelectable, true);
	setAcceptHoverEvents(true);
	syncFromModel();
}

CommentBoxGraphicsItem::~CommentBoxGraphicsItem()
{
	if (m_undoTxOpen)
	{
		m_model.cancelUndoTransaction();
		m_undoTxOpen = false;
	}
}

void CommentBoxGraphicsItem::syncFromModel()
{
	const Core::CommentBox *box = m_model.findCommentBox(m_commentId);
	if (!box)
		return;

	prepareGeometryChange();
	m_title = box->title.isEmpty() ? QStringLiteral("Comment") : box->title;
	m_size = QSizeF(std::max(kMinWidth, box->size.width()), std::max(kMinHeight, box->size.height()));
	const QColor c(box->colorHex);
	m_color = c.isValid() ? c : QColor(82, 85, 92);
	setPos(box->position);
	update();
}

QRectF CommentBoxGraphicsItem::headerRect() const
{
	return QRectF(0.0, 0.0, m_size.width(), kHeaderHeight);
}

QRectF CommentBoxGraphicsItem::resizeHandleRect() const
{
	return QRectF(
		m_size.width() - kResizeGripSize,
		m_size.height() - kResizeGripSize,
		kResizeGripSize,
		kResizeGripSize);
}

QRectF CommentBoxGraphicsItem::boundingRect() const
{
	return QRectF(0.0, 0.0, m_size.width(), m_size.height());
}

QPainterPath CommentBoxGraphicsItem::shape() const
{
	QPainterPath p;
	p.addRect(headerRect());
	p.addRect(resizeHandleRect());
	return p;
}

void CommentBoxGraphicsItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
	const QRectF bounds = boundingRect();
	const QRectF hdr = headerRect();
	constexpr double kRadius = 3.0;

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	QPainterPath boxPath;
	boxPath.addRoundedRect(bounds, kRadius, kRadius);

	QColor bodyFill = m_color;
	bodyFill.setAlpha(38);
	QColor hdrFill = m_color;
	hdrFill.setAlpha(175);

	painter->save();
	painter->setClipPath(boxPath);
	painter->fillRect(bounds, bodyFill);
	painter->fillRect(hdr, hdrFill);
	painter->setPen(QPen(QColor(28, 29, 31, 140), 1.0));
	painter->drawLine(QPointF(0.0, hdr.bottom()), QPointF(m_size.width(), hdr.bottom()));
	painter->restore();

	const bool sel = isSelected();
	QColor borderColor = sel ? QColor(240, 155, 44, 235) : m_color.lighter(120);
	if (!sel)
		borderColor.setAlpha(150);
	painter->setPen(QPen(borderColor, sel ? 1.8 : 1.0));
	painter->setBrush(Qt::NoBrush);
	painter->drawRoundedRect(bounds, kRadius, kRadius);

	QFont f = painter->font();
	f.setBold(true);
	f.setPointSizeF(std::max(9.5, f.pointSizeF()));
	painter->setFont(f);
	painter->setPen(QColor(236, 238, 239));
	painter->drawText(
		hdr.adjusted(8.0, 0.0, -8.0, 0.0),
		Qt::AlignVCenter | Qt::AlignLeft,
		m_title);

	// Bottom-right resize grip indicator
	QColor gripColor(200, 203, 208, sel ? 185 : 105);
	painter->setPen(QPen(gripColor, 1.4));
	const double r = m_size.width();
	const double b = m_size.height();
	painter->drawLine(QPointF(r - 12.0, b - 4.0), QPointF(r - 4.0, b - 12.0));
	painter->drawLine(QPointF(r - 7.0, b - 4.0), QPointF(r - 4.0, b - 7.0));

	painter->restore();
}

void CommentBoxGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	if (!event || event->button() != Qt::LeftButton)
	{
		QGraphicsObject::mousePressEvent(event);
		return;
	}

	if (resizeHandleRect().contains(event->pos()))
	{
		if (scene())
			scene()->clearSelection();
		setSelected(true);
		Q_EMIT commentSelected(m_commentId);

		m_dragMode = DragMode::Resize;
		m_dragStartScenePos = event->scenePos();
		m_initialSize = m_size;
		m_model.beginUndoTransaction(QStringLiteral("Resize Comment"));
		m_undoTxOpen = true;
		event->accept();
		return;
	}

	if (headerRect().contains(event->pos()))
	{
		if (!(event->modifiers() & Qt::ControlModifier) && !isSelected() && scene())
			scene()->clearSelection();
		setSelected(true);
		Q_EMIT commentSelected(m_commentId);

		m_dragMode = DragMode::Move;
		m_dragStartScenePos = event->scenePos();
		m_initialPos = pos();
		m_draggedNodes.clear();
		m_model.beginUndoTransaction(QStringLiteral("Move Comment"));
		m_undoTxOpen = true;

		if (scene() && !(event->modifiers() & Qt::AltModifier))
		{
			const QRectF boxSceneRect = mapRectToScene(boundingRect());
			for (QGraphicsItem *item : scene()->items())
			{
				if (auto *ngo = qgraphicsitem_cast<QtNodes::NodeGraphicsObject *>(item))
				{
					if (boxSceneRect.contains(ngo->sceneBoundingRect().center()))
					{
						const QPointF np = m_model.nodeData(ngo->nodeId(), QtNodes::NodeRole::Position).toPointF();
						m_draggedNodes.emplace_back(ngo->nodeId(), np);
					}
				}
			}
		}

		event->accept();
		return;
	}

	QGraphicsObject::mousePressEvent(event);
}

void CommentBoxGraphicsItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	if (!event || m_dragMode == DragMode::None)
	{
		QGraphicsObject::mouseMoveEvent(event);
		return;
	}

	const QPointF delta = event->scenePos() - m_dragStartScenePos;
	if (m_dragMode == DragMode::Resize)
	{
		prepareGeometryChange();
		m_size = QSizeF(
			std::max(kMinWidth, m_initialSize.width() + delta.x()),
			std::max(kMinHeight, m_initialSize.height() + delta.y()));
		update();
		event->accept();
		return;
	}

	if (m_dragMode == DragMode::Move)
	{
		setPos(m_initialPos + delta);
		for (const auto &[nid, initNodePos] : m_draggedNodes)
			m_model.setNodeData(nid, QtNodes::NodeRole::Position, initNodePos + delta);
		event->accept();
		return;
	}
}

void CommentBoxGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	if (m_dragMode != DragMode::None)
	{
		m_dragMode = DragMode::None;
		m_draggedNodes.clear();
		m_model.updateCommentBox(m_commentId, m_title, pos(), m_size, m_color.name());
		if (m_undoTxOpen)
		{
			m_model.endUndoTransaction();
			m_undoTxOpen = false;
		}
		event->accept();
		return;
	}
	QGraphicsObject::mouseReleaseEvent(event);
}

void CommentBoxGraphicsItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
	if (event && event->button() == Qt::LeftButton && headerRect().contains(event->pos()))
	{
		bool ok = false;
		const QString newTitle = QInputDialog::getText(
			nullptr,
			QStringLiteral("Rename Comment"),
			QStringLiteral("Comment title:"),
			QLineEdit::Normal,
			m_title,
			&ok);
		if (ok && !newTitle.trimmed().isEmpty())
			m_model.updateCommentBox(m_commentId, newTitle.trimmed(), pos(), m_size, m_color.name());
		event->accept();
		return;
	}
	QGraphicsObject::mouseDoubleClickEvent(event);
}

} // namespace LogicGraph::Editor
