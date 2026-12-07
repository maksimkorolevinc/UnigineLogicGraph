#include "MathNodes.h"

#include <algorithm>
#include <cmath>

namespace LogicGraph
{

// ---- BinaryFloatOpModel ----

unsigned int BinaryFloatOpModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 2 : 1;
}

QtNodes::NodeDataType BinaryFloatOpModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString BinaryFloatOpModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
		return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
	return QStringLiteral("Result");
}

std::shared_ptr<QtNodes::NodeData> BinaryFloatOpModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void BinaryFloatOpModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0)
		m_lhs = f;
	else
		m_rhs = f;

	compute();
}

// ---- Add / Subtract / Multiply / Divide ----

void AddNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (a && b)
	{
		m_result = std::make_shared<FloatData>(a->value() + b->value());
		setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

void SubtractNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (a && b)
	{
		m_result = std::make_shared<FloatData>(a->value() - b->value());
		setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

void MultiplyNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (a && b)
	{
		m_result = std::make_shared<FloatData>(a->value() * b->value());
		setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

void DivideNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (a && b)
	{
		if (std::abs(b->value()) < 1e-12)
		{
			m_result.reset();
			setValidationState({QtNodes::NodeValidationState::State::Error, QStringLiteral("Division by zero")});
			Q_EMIT dataInvalidated(0);
			return;
		}
		m_result = std::make_shared<FloatData>(a->value() / b->value());
		setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
		Q_EMIT dataInvalidated(0);
	}
}

// ---- ClampNodeModel ----

unsigned int ClampNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 3 : 1;
}

QtNodes::NodeDataType ClampNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString ClampNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Out");

	switch (portIndex)
	{
	case 0: return QStringLiteral("Value");
	case 1: return QStringLiteral("Min");
	case 2: return QStringLiteral("Max");
	default: return {};
	}
}

std::shared_ptr<QtNodes::NodeData> ClampNodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void ClampNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0)
		m_value = f;
	else if (portIndex == 1)
		m_min = f;
	else if (portIndex == 2)
		m_max = f;

	compute();
}

void ClampNodeModel::compute()
{
	auto val = m_value.lock();
	if (!val)
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
		return;
	}

	const double lo = m_min.lock() ? m_min.lock()->value() : 0.0;
	const double hi = m_max.lock() ? m_max.lock()->value() : 1.0;
	const double low = std::min(lo, hi);
	const double high = std::max(lo, hi);
	m_result = std::make_shared<FloatData>(std::clamp(val->value(), low, high));
	Q_EMIT dataUpdated(0);
}

// ---- MakeVec3NodeModel ----

unsigned int MakeVec3NodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 3 : 1;
}

QtNodes::NodeDataType MakeVec3NodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? FloatData().type() : Vec3Data().type();
}

QString MakeVec3NodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Vec3");

	switch (portIndex)
	{
	case 0: return QStringLiteral("X");
	case 1: return QStringLiteral("Y");
	case 2: return QStringLiteral("Z");
	default: return {};
	}
}

std::shared_ptr<QtNodes::NodeData> MakeVec3NodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void MakeVec3NodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0)
		m_x = f;
	else if (portIndex == 1)
		m_y = f;
	else if (portIndex == 2)
		m_z = f;

	compute();
}

void MakeVec3NodeModel::compute()
{
	const double x = m_x.lock() ? m_x.lock()->value() : 0.0;
	const double y = m_y.lock() ? m_y.lock()->value() : 0.0;
	const double z = m_z.lock() ? m_z.lock()->value() : 0.0;
	m_result = std::make_shared<Vec3Data>(x, y, z);
	Q_EMIT dataUpdated(0);
}

// ---- BreakVec3NodeModel ----

unsigned int BreakVec3NodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 3;
}

QtNodes::NodeDataType BreakVec3NodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? Vec3Data().type() : FloatData().type();
}

QString BreakVec3NodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
		return QStringLiteral("Vec3");

	switch (portIndex)
	{
	case 0: return QStringLiteral("X");
	case 1: return QStringLiteral("Y");
	case 2: return QStringLiteral("Z");
	default: return {};
	}
}

std::shared_ptr<QtNodes::NodeData> BreakVec3NodeModel::outData(QtNodes::PortIndex port)
{
	switch (port)
	{
	case 0: return m_x;
	case 1: return m_y;
	case 2: return m_z;
	default: return nullptr;
	}
}

void BreakVec3NodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	if (auto v = std::dynamic_pointer_cast<Vec3Data>(data))
	{
		m_x = std::make_shared<FloatData>(v->x());
		m_y = std::make_shared<FloatData>(v->y());
		m_z = std::make_shared<FloatData>(v->z());
		Q_EMIT dataUpdated(0);
		Q_EMIT dataUpdated(1);
		Q_EMIT dataUpdated(2);
	}
	else
	{
		m_x.reset();
		m_y.reset();
		m_z.reset();
		Q_EMIT dataInvalidated(0);
		Q_EMIT dataInvalidated(1);
		Q_EMIT dataInvalidated(2);
	}
}

} // namespace LogicGraph
