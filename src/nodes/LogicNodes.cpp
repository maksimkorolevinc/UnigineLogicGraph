#include "LogicNodes.h"

#include <QJsonObject>

#include <cmath>

namespace LogicGraph
{

// ---- CompareFloatNodeModel ----

unsigned int CompareFloatNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 2 : 1;
}

QtNodes::NodeDataType CompareFloatNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? FloatData().type() : BoolData().type();
}

QString CompareFloatNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Result");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}

std::shared_ptr<QtNodes::NodeData> CompareFloatNodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void CompareFloatNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0)
		m_lhs = f;
	else
		m_rhs = f;
	compute();
}

QWidget *CompareFloatNodeModel::embeddedWidget()
{
	if (!m_combo)
	{
		m_combo = new QComboBox();
		m_combo->addItems({
			QStringLiteral("=="),
			QStringLiteral("!="),
			QStringLiteral("<"),
			QStringLiteral("<="),
			QStringLiteral(">"),
			QStringLiteral(">="),
		});
		m_combo->setCurrentIndex(m_opIndex);
		connect(m_combo, &QComboBox::currentIndexChanged, this, [this](int idx) {
			m_opIndex = idx;
			compute();
		});
	}
	return m_combo;
}

QJsonObject CompareFloatNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("op")] = m_opIndex;
	return json;
}

void CompareFloatNodeModel::load(QJsonObject const &p)
{
	m_opIndex = p[QStringLiteral("op")].toInt(0);
	if (m_combo)
	{
		const bool prev = m_combo->blockSignals(true);
		m_combo->setCurrentIndex(m_opIndex);
		m_combo->blockSignals(prev);
	}
	compute();
}

void CompareFloatNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (!a || !b)
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
		return;
	}

	const double av = a->value();
	const double bv = b->value();
	constexpr double eps = 1e-9;

	bool res = false;
	switch (m_opIndex)
	{
	case 0: res = std::abs(av - bv) <= eps; break;
	case 1: res = std::abs(av - bv) > eps; break;
	case 2: res = av < bv; break;
	case 3: res = av <= bv; break;
	case 4: res = av > bv; break;
	case 5: res = av >= bv; break;
	default: break;
	}

	m_result = std::make_shared<BoolData>(res);
	Q_EMIT dataUpdated(0);
}

// ---- LogicAndNodeModel ----

unsigned int LogicAndNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 2 : 1;
}

QtNodes::NodeDataType LogicAndNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return BoolData().type();
}

QString LogicAndNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Out");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}

std::shared_ptr<QtNodes::NodeData> LogicAndNodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void LogicAndNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto b = std::dynamic_pointer_cast<BoolData>(data);
	if (portIndex == 0)
		m_lhs = b;
	else
		m_rhs = b;
	compute();
}

void LogicAndNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (a && b)
	{
		m_result = std::make_shared<BoolData>(a->value() && b->value());
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

// ---- LogicOrNodeModel ----

unsigned int LogicOrNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 2 : 1;
}

QtNodes::NodeDataType LogicOrNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return BoolData().type();
}

QString LogicOrNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Out");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}

std::shared_ptr<QtNodes::NodeData> LogicOrNodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void LogicOrNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto b = std::dynamic_pointer_cast<BoolData>(data);
	if (portIndex == 0)
		m_lhs = b;
	else
		m_rhs = b;
	compute();
}

void LogicOrNodeModel::compute()
{
	auto a = m_lhs.lock();
	auto b = m_rhs.lock();
	if (a && b)
	{
		m_result = std::make_shared<BoolData>(a->value() || b->value());
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

// ---- LogicNotNodeModel ----

unsigned int LogicNotNodeModel::nPorts(QtNodes::PortType) const
{
	return 1;
}

QtNodes::NodeDataType LogicNotNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return BoolData().type();
}

QString LogicNotNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? QStringLiteral("In") : QStringLiteral("Out");
}

std::shared_ptr<QtNodes::NodeData> LogicNotNodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void LogicNotNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	if (auto b = std::dynamic_pointer_cast<BoolData>(data))
	{
		m_result = std::make_shared<BoolData>(!b->value());
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

// ---- SelectFloatNodeModel ----

unsigned int SelectFloatNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 3 : 1;
}

QtNodes::NodeDataType SelectFloatNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In && portIndex == 0)
		return BoolData().type();
	return FloatData().type();
}

QString SelectFloatNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Out");

	switch (portIndex)
	{
	case 0: return QStringLiteral("Cond");
	case 1: return QStringLiteral("True");
	case 2: return QStringLiteral("False");
	default: return {};
	}
}

std::shared_ptr<QtNodes::NodeData> SelectFloatNodeModel::outData(QtNodes::PortIndex)
{
	return m_result;
}

void SelectFloatNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	if (portIndex == 0)
		m_condition = std::dynamic_pointer_cast<BoolData>(data);
	else if (portIndex == 1)
		m_trueValue = std::dynamic_pointer_cast<FloatData>(data);
	else if (portIndex == 2)
		m_falseValue = std::dynamic_pointer_cast<FloatData>(data);

	compute();
}

void SelectFloatNodeModel::compute()
{
	auto cond = m_condition.lock();
	if (!cond)
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
		return;
	}

	auto chosen = cond->value() ? m_trueValue.lock() : m_falseValue.lock();
	if (chosen)
	{
		m_result = std::make_shared<FloatData>(chosen->value());
		Q_EMIT dataUpdated(0);
	}
	else
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
	}
}

} // namespace LogicGraph
