#include "BlueprintPainters.h"
#include "BlueprintGraphModel.h"

#include <QtNodes/AbstractNodeGeometry>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/ConnectionIdUtils>
#include <QtNodes/NodeData>
#include <QtNodes/NodeDelegateModel>
#include <QtNodes/NodeState>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/ConnectionState.hpp>
#include <QtNodes/internal/NodeGraphicsObject.hpp>

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPolygonF>

#include <cmath>

namespace LogicGraph::Editor
{

namespace
{

QColor colorForType(const BlueprintGraphModel *model, const QString &typeId)
{
	if (model)
	{
		if (const Core::TypeDescriptor *td = model->types().findType(typeId); td && td->isExec)
			return QColor(248, 250, 252);
		const QColor c(model->types().colorHexForType(typeId));
		if (c.isValid())
			return c;
	}
	if (typeId == QStringLiteral("core.exec"))
		return QColor(248, 250, 252);
	return QColor(154, 164, 180);
}

void drawExecArrow(QPainter *painter, const QPointF &center, double scale, bool filled, const QColor &color)
{
	const double hw = 5.4 * scale;
	const double hh = 5.4 * scale;
	QPolygonF poly;
	poly << QPointF(center.x() - hw, center.y() - hh)
		 << QPointF(center.x() + 0.5 * hw * 0.2, center.y() - hh)
		 << QPointF(center.x() + hw, center.y())
		 << QPointF(center.x() + 0.5 * hw * 0.2, center.y() + hh)
		 << QPointF(center.x() - hw, center.y() + hh);

	painter->save();
	painter->setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	painter->setBrush(filled ? QBrush(color) : QBrush(QColor(38, 39, 41)));
	painter->drawPolygon(poly);
	painter->restore();
}

void drawDataPinCircle(QPainter *painter, const QPointF &center, double scale, bool filled, const QColor &color)
{
	const double r = 4.6 * scale;
	painter->save();
	painter->setPen(QPen(color, 1.5));
	painter->setBrush(filled ? QBrush(color) : QBrush(QColor(38, 39, 41)));
	painter->drawEllipse(center, r, r);
	painter->restore();
}

void drawArrayPinGrid(QPainter *painter, const QPointF &center, double scale, bool filled, const QColor &color)
{
	const double cell = 2.4 * scale;
	const double step = 3.2 * scale;
	painter->save();
	painter->setPen(Qt::NoPen);
	for (int row = -1; row <= 1; ++row)
	{
		for (int col = -1; col <= 1; ++col)
		{
			const bool isCenter = (row == 0 && col == 0);
			const QRectF r(
				center.x() + col * step - cell * 0.5,
				center.y() + row * step - cell * 0.5,
				cell,
				cell);
			if (isCenter && !filled)
				painter->setBrush(QColor(38, 39, 41));
			else
				painter->setBrush(color);
			painter->drawRect(r);
		}
	}
	painter->restore();
}

QPainterPath buildCubicPath(QtNodes::ConnectionGraphicsObject const &cgo)
{
	const QPointF &in = cgo.endPoint(QtNodes::PortType::In);
	const QPointF &out = cgo.endPoint(QtNodes::PortType::Out);
	const auto c1c2 = cgo.pointsC1C2();

	QPainterPath cubic(out);
	cubic.cubicTo(c1c2.first, c1c2.second, in);
	return cubic;
}

} // namespace

void BlueprintNodePainter::paint(QPainter *painter, QtNodes::NodeGraphicsObject &ngo) const
{
	const auto *bpModel = dynamic_cast<const BlueprintGraphModel *>(&ngo.graphModel());
	QtNodes::AbstractGraphModel &model = ngo.graphModel();
	const QtNodes::NodeId nodeId = ngo.nodeId();
	QtNodes::AbstractNodeGeometry &geometry = ngo.nodeScene()->nodeGeometry();
	const QSize size = geometry.size(nodeId);

	if (bpModel && bpModel->isRerouteNode(nodeId))
	{
		const QPointF pIn = geometry.portPosition(nodeId, QtNodes::PortType::In, 0);
		const QPointF pOut = geometry.portPosition(nodeId, QtNodes::PortType::Out, 0);
		const auto dataType = model.portData(nodeId, QtNodes::PortType::Out, 0, QtNodes::PortRole::DataType)
								  .value<QtNodes::NodeDataType>();
		const QColor pinColor = colorForType(bpModel, dataType.id);
		const bool isExec = (dataType.id == QStringLiteral("core.exec"));
		const double midY = (pIn.y() + pOut.y()) * 0.5;
		const QRectF pill(0.0, midY - 10.0, size.width(), 20.0);

		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, true);

		QColor bg(48, 49, 52, 245);
		if (ngo.nodeState().hovered())
			bg = bg.lighter(115);
		const double traceHeat = bpModel->nodeTraceHeat(nodeId);
		const bool pausedHere = bpModel->isNodePaused(nodeId);
		if (traceHeat > 0.01 || pausedHere)
		{
			const int alpha = pausedHere ? 170 : static_cast<int>(traceHeat * 140.0);
			painter->setPen(QPen(QColor(255, 168, 42, alpha), 6.0));
			painter->setBrush(Qt::NoBrush);
			painter->drawRoundedRect(pill.adjusted(-1.5, -1.5, 1.5, 1.5), 11.5, 11.5);
		}
		const QColor border = (pausedHere || traceHeat > 0.01)
			? QColor(255, 178, 52)
			: (ngo.isSelected() ? QColor(240, 155, 44) : QColor(86, 88, 92));
		const double borderW = (pausedHere || ngo.isSelected()) ? 2.2 : (traceHeat > 0.01 ? 2.0 : 1.3);

		painter->setPen(QPen(border, borderW));
		painter->setBrush(bg);
		painter->drawRoundedRect(pill, 10.0, 10.0);

		if (bpModel->hasBreakpoint(nodeId))
		{
			const QRectF bpRect(-4.0, pill.top() - 4.0, 10.0, 10.0);
			painter->setPen(QPen(QColor(22, 24, 28), 1.3));
			painter->setBrush(QColor(224, 56, 64));
			painter->drawEllipse(bpRect);
		}

		painter->setPen(Qt::NoPen);
		painter->setBrush(pinColor);
		painter->drawEllipse(QPointF(size.width() * 0.5, midY), 3.2, 3.2);

		const bool inConn = !model.connections(nodeId, QtNodes::PortType::In, 0).empty();
		const bool outConn = !model.connections(nodeId, QtNodes::PortType::Out, 0).empty();
		if (isExec)
		{
			drawExecArrow(painter, pIn, 1.0, inConn, pinColor);
			drawExecArrow(painter, pOut, 1.0, outConn, pinColor);
		}
		else if (Core::isArrayTypeId(dataType.id))
		{
			drawArrayPinGrid(painter, pIn, 1.0, inConn, pinColor);
			drawArrayPinGrid(painter, pOut, 1.0, outConn, pinColor);
		}
		else
		{
			drawDataPinCircle(painter, pIn, 1.0, inConn, pinColor);
			drawDataPinCircle(painter, pOut, 1.0, outConn, pinColor);
		}

		if (ngo.nodeState().connectionForReaction())
			ngo.nodeState().resetConnectionForReaction();

		painter->restore();
		return;
	}

	const QRectF boundary(0.0, 0.0, size.width(), size.height());
	constexpr double kRadius = 3.0;

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	// Soft drop shadow
	{
		painter->setPen(Qt::NoPen);
		QColor shadow(0, 0, 0, 80);
		painter->setBrush(shadow);
		painter->drawRoundedRect(boundary.translated(1.5, 2.5).adjusted(-1.0, -1.0, 1.0, 1.0), kRadius + 1.0, kRadius + 1.0);
	}

	// Card body
	QPainterPath cardPath;
	cardPath.addRoundedRect(boundary, kRadius, kRadius);

	const QColor headerColor = bpModel ? bpModel->nodeHeaderColor(nodeId) : QColor(86, 88, 92);
	const QRectF capRect = geometry.captionRect(nodeId);
	const double headerHeight = std::max(22.0, capRect.height() + 10.0);

	painter->save();
	painter->setClipPath(cardPath);
	painter->fillRect(boundary, QColor(48, 49, 52, 246));

	QLinearGradient headerGrad(0.0, 0.0, 0.0, headerHeight);
	headerGrad.setColorAt(0.0, headerColor);
	headerGrad.setColorAt(1.0, headerColor.darker(118));
	painter->fillRect(QRectF(0.0, 0.0, size.width(), headerHeight), headerGrad);

	// Subtle top specular hairline + crisp divider beneath header
	painter->setPen(QPen(QColor(255, 255, 255, 22), 1.0));
	painter->drawLine(QPointF(0.0, 0.5), QPointF(size.width(), 0.5));
	painter->setPen(QPen(QColor(28, 29, 31), 1.0));
	painter->drawLine(QPointF(0.0, headerHeight), QPointF(size.width(), headerHeight));
	painter->restore();

	const double traceHeat = bpModel ? bpModel->nodeTraceHeat(nodeId) : 0.0;
	const bool hasBp = bpModel && bpModel->hasBreakpoint(nodeId);
	const bool pausedHere = bpModel && bpModel->isNodePaused(nodeId);

	if (traceHeat > 0.01 || pausedHere)
	{
		const int outerAlpha = pausedHere ? 155 : static_cast<int>(traceHeat * 125.0);
		painter->setPen(QPen(QColor(255, 168, 42, outerAlpha), 6.0));
		painter->setBrush(Qt::NoBrush);
		painter->drawRoundedRect(boundary.adjusted(-1.5, -1.5, 1.5, 1.5), kRadius + 1.5, kRadius + 1.5);
	}

	// Border reflecting selection, hover, trace glow, and validation diagnostics
	QColor borderColor = ngo.isSelected() ? QColor(240, 155, 44) : QColor(28, 29, 31);
	double borderWidth = ngo.isSelected() ? 2.0 : (ngo.nodeState().hovered() ? 1.5 : 1.2);
	if (ngo.nodeState().hovered() && !ngo.isSelected())
		borderColor = QColor(132, 136, 142);

	const QVariant valVar = model.nodeData(nodeId, QtNodes::NodeRole::ValidationState);
	QtNodes::NodeValidationState valState;
	if (valVar.canConvert<QtNodes::NodeValidationState>())
		valState = valVar.value<QtNodes::NodeValidationState>();

	if (valState._state == QtNodes::NodeValidationState::State::Error)
	{
		borderColor = QColor(235, 86, 86);
		borderWidth = 2.0;
	}
	else if (valState._state == QtNodes::NodeValidationState::State::Warning)
	{
		borderColor = QColor(235, 178, 56);
		borderWidth = 1.8;
	}
	else if (pausedHere)
	{
		borderColor = QColor(255, 206, 72);
		borderWidth = 2.6;
	}
	else if (traceHeat > 0.01)
	{
		const int alpha = std::clamp(static_cast<int>(traceHeat * 235.0), 40, 235);
		borderColor = QColor(255, 168, 42, alpha);
		borderWidth = 2.4;
	}

	painter->setPen(QPen(borderColor, borderWidth));
	painter->setBrush(Qt::NoBrush);
	painter->drawRoundedRect(boundary, kRadius, kRadius);

	if (hasBp)
	{
		const QRectF bpRect(-5.0, -5.0, 12.0, 12.0);
		painter->setPen(QPen(pausedHere ? QColor(255, 240, 180) : QColor(22, 24, 28), pausedHere ? 1.8 : 1.4));
		painter->setBrush(QColor(224, 56, 64));
		painter->drawEllipse(bpRect);
	}

	if (pausedHere)
	{
		painter->save();
		const QRectF badgeRect(std::max(10.0, size.width() * 0.5 - 28.0), -7.0, 56.0, 14.0);
		painter->setPen(QPen(QColor(28, 29, 31), 1.2));
		painter->setBrush(QColor(242, 184, 52));
		painter->drawRoundedRect(badgeRect, 3.0, 3.0);

		QFont pf = painter->font();
		pf.setPointSizeF(std::max(7.0, pf.pointSizeF() - 1.5));
		pf.setBold(true);
		painter->setFont(pf);
		painter->setPen(QColor(24, 24, 26));
		painter->drawText(badgeRect, Qt::AlignCenter, QStringLiteral("PAUSED"));
		painter->restore();
	}

	// Caption
	if (model.nodeData(nodeId, QtNodes::NodeRole::CaptionVisible).toBool())
	{
		const QString caption = model.nodeData(nodeId, QtNodes::NodeRole::Caption).toString();
		QFont capFont = painter->font();
		capFont.setBold(true);
		painter->setFont(capFont);
		painter->setPen(QColor(244, 247, 252));
		const QFontMetricsF fm(capFont);
		const QRectF textBound = fm.boundingRect(caption);
		const QPointF capPos = geometry.captionPosition(nodeId);
		const double centerX = capPos.x() + capRect.width() * 0.5;
		painter->drawText(QPointF(centerX - textBound.width() * 0.5, capPos.y()), caption);
		capFont.setBold(false);
		painter->setFont(capFont);
	}

	// Ports & labels
	for (QtNodes::PortType portType : {QtNodes::PortType::Out, QtNodes::PortType::In})
	{
		const auto countRole = (portType == QtNodes::PortType::Out)
			? QtNodes::NodeRole::OutPortCount
			: QtNodes::NodeRole::InPortCount;
		const unsigned int count = model.nodeData(nodeId, countRole).toUInt();

		for (QtNodes::PortIndex portIndex = 0; portIndex < count; ++portIndex)
		{
			const QPointF p = geometry.portPosition(nodeId, portType, portIndex);
			const auto dataType = model.portData(nodeId, portType, portIndex, QtNodes::PortRole::DataType)
									  .value<QtNodes::NodeDataType>();
			const bool connected = !model.connections(nodeId, portType, portIndex).empty();

			double reactionScale = 1.0;
			if (auto const *cgo = ngo.nodeState().connectionForReaction())
			{
				const QtNodes::PortType requiredPort = cgo->connectionState().requiredPort();
				if (requiredPort == portType)
				{
					const QtNodes::ConnectionId candidate = QtNodes::makeCompleteConnectionId(
						cgo->connectionId(),
						nodeId,
						portIndex);
					const bool possible = model.connectionPossible(candidate);
					QPointF cp = cgo->sceneTransform().map(cgo->endPoint(requiredPort));
					cp = ngo.sceneTransform().inverted().map(cp);
					const QPointF diff = cp - p;
					const double dist = std::sqrt(QPointF::dotProduct(diff, diff));
					if (possible)
					{
						constexpr double kThres = 40.0;
						reactionScale = (dist < kThres) ? (1.75 - 0.75 * (dist / kThres)) : 1.0;
					}
					else
					{
						constexpr double kThres = 65.0;
						reactionScale = (dist < kThres) ? (0.45 + 0.55 * (dist / kThres)) : 1.0;
					}
				}
			}

			const QColor pinColor = colorForType(bpModel, dataType.id);
			const bool isExec = (dataType.id == QStringLiteral("core.exec"));
			if (isExec)
				drawExecArrow(painter, p, reactionScale, connected, pinColor);
			else if (Core::isArrayTypeId(dataType.id))
				drawArrayPinGrid(painter, p, reactionScale, connected, pinColor);
			else
				drawDataPinCircle(painter, p, reactionScale, connected, pinColor);

			const QString portCap = model.portData(nodeId, portType, portIndex, QtNodes::PortRole::Caption).toString();
			if (!portCap.isEmpty())
			{
				const QPointF tp = geometry.portTextPosition(nodeId, portType, portIndex);
				if (portType == QtNodes::PortType::In && !connected)
				{
					const int parenIdx = portCap.indexOf(QStringLiteral(" ("));
					if (parenIdx > 0 && portCap.endsWith(QLatin1Char(')')))
					{
						const QString mainPart = portCap.left(parenIdx);
						const QString valuePart = portCap.mid(parenIdx);
						painter->setPen(QColor(218, 220, 224));
						painter->drawText(tp, mainPart);
						const double adv = QFontMetricsF(painter->font()).horizontalAdvance(mainPart);
						painter->setPen(QColor(142, 146, 153));
						painter->drawText(QPointF(tp.x() + adv, tp.y()), valuePart);
						continue;
					}
				}

				painter->setPen(connected ? QColor(232, 234, 237) : QColor(190, 193, 198));
				painter->drawText(tp, portCap);
			}
		}
	}

	if (ngo.nodeState().connectionForReaction())
		ngo.nodeState().resetConnectionForReaction();

	// Validation badge
	if (valState._state != QtNodes::NodeValidationState::State::Valid)
	{
		const QColor badgeColor = (valState._state == QtNodes::NodeValidationState::State::Error)
			? QColor(232, 76, 76)
			: QColor(242, 184, 58);
		const QRectF badgeRect(size.width() - 16.0, -7.0, 15.0, 15.0);
		painter->setPen(QPen(QColor(20, 22, 26), 1.4));
		painter->setBrush(badgeColor);
		painter->drawEllipse(badgeRect);

		QFont f = painter->font();
		f.setBold(true);
		painter->setFont(f);
		painter->setPen(QColor(255, 255, 255));
		painter->drawText(badgeRect, Qt::AlignCenter, QStringLiteral("!"));
	}

	painter->restore();
}

void BlueprintConnectionPainter::paint(QPainter *painter, QtNodes::ConnectionGraphicsObject const &cgo) const
{
	const auto *bpModel = dynamic_cast<const BlueprintGraphModel *>(&cgo.graphModel());
	const QtNodes::ConnectionState &state = cgo.connectionState();
	const QPainterPath cubic = buildCubicPath(cgo);

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	if (state.requiresPort() || state.frozen())
	{
		QColor draftColor(170, 180, 198);
		const auto cid = cgo.connectionId();
		if (bpModel)
		{
			if (cid.outNodeId != QtNodes::InvalidNodeId)
			{
				if (auto pin = bpModel->pinDescriptor(cid.outNodeId, QtNodes::PortType::Out, cid.outPortIndex))
					draftColor = colorForType(bpModel, pin->typeId);
			}
			else if (cid.inNodeId != QtNodes::InvalidNodeId)
			{
				if (auto pin = bpModel->pinDescriptor(cid.inNodeId, QtNodes::PortType::In, cid.inPortIndex))
					draftColor = colorForType(bpModel, pin->typeId);
			}
		}

		QPen draftPen(draftColor, 2.2, Qt::DashLine, Qt::RoundCap);
		painter->setPen(draftPen);
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(cubic);
		painter->restore();
		return;
	}

	const auto cid = cgo.connectionId();
	const auto outType = cgo.graphModel()
							 .portData(cid.outNodeId, QtNodes::PortType::Out, cid.outPortIndex, QtNodes::PortRole::DataType)
							 .value<QtNodes::NodeDataType>();
	const auto inType = cgo.graphModel()
							.portData(cid.inNodeId, QtNodes::PortType::In, cid.inPortIndex, QtNodes::PortRole::DataType)
							.value<QtNodes::NodeDataType>();

	const bool isExec = (outType.id == QStringLiteral("core.exec"));
	const double baseWidth = isExec ? 2.8 : 2.1;
	const double wireHeat = bpModel ? bpModel->connectionTraceHeat(cid) : 0.0;

	if (wireHeat > 0.01)
	{
		const int haloAlpha = std::clamp(static_cast<int>(wireHeat * 175.0), 20, 175);
		painter->setPen(QPen(QColor(255, 148, 32, haloAlpha), baseWidth * 3.0, Qt::SolidLine, Qt::RoundCap));
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(cubic);
	}

	if (state.hovered() || cgo.isSelected())
	{
		const QColor halo = cgo.isSelected() ? QColor(240, 155, 44, 145) : QColor(196, 218, 232, 105);
		painter->setPen(QPen(halo, baseWidth * 2.2, Qt::SolidLine, Qt::RoundCap));
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(cubic);
	}

	QColor outColor = colorForType(bpModel, outType.id);
	QColor inColor = colorForType(bpModel, inType.id);
	if (cgo.isSelected())
	{
		outColor = outColor.lighter(125);
		inColor = inColor.lighter(125);
	}

	if (wireHeat > 0.01)
	{
		const int coreAlpha = std::clamp(static_cast<int>(wireHeat * 255.0), 40, 255);
		painter->setPen(QPen(QColor(255, 228, 136, coreAlpha), baseWidth * 1.2, Qt::SolidLine, Qt::RoundCap));
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(cubic);
	}
	else if (outType.id == inType.id || isExec)
	{
		painter->setPen(QPen(outColor, baseWidth, Qt::SolidLine, Qt::RoundCap));
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(cubic);
	}
	else
	{
		constexpr int kSegments = 40;
		painter->setBrush(Qt::NoBrush);
		for (int i = 0; i < kSegments; ++i)
		{
			const double t0 = static_cast<double>(i) / kSegments;
			const double t1 = static_cast<double>(i + 1) / kSegments;
			painter->setPen(QPen(i < kSegments / 2 ? outColor : inColor, baseWidth, Qt::SolidLine, Qt::RoundCap));
			painter->drawLine(cubic.pointAtPercent(t0), cubic.pointAtPercent(t1));
		}

		// Clean auto-coercion diamond badge at midpoint
		const QPointF mid = cubic.pointAtPercent(0.5);
		QPolygonF diamond;
		diamond << QPointF(mid.x(), mid.y() - 5.0)
				<< QPointF(mid.x() + 5.0, mid.y())
				<< QPointF(mid.x(), mid.y() + 5.0)
				<< QPointF(mid.x() - 5.0, mid.y());
		painter->setPen(QPen(QColor(28, 29, 31), 1.3));
		painter->setBrush(inColor);
		painter->drawPolygon(diamond);
	}

	painter->restore();
}

QPainterPath BlueprintConnectionPainter::getPainterStroke(QtNodes::ConnectionGraphicsObject const &cgo) const
{
	const QPainterPath cubic = buildCubicPath(cgo);
	const QPointF &out = cgo.endPoint(QtNodes::PortType::Out);
	QPainterPath result(out);
	constexpr int kSegments = 20;
	for (int i = 0; i < kSegments; ++i)
	{
		const double ratio = static_cast<double>(i + 1) / kSegments;
		result.lineTo(cubic.pointAtPercent(ratio));
	}
	QPainterPathStroker stroker;
	stroker.setWidth(11.0);
	return stroker.createStroke(result);
}

} // namespace LogicGraph::Editor
