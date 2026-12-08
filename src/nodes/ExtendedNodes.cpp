#include "ExtendedNodes.h"

#include <UnigineLog.h>
#include <UnigineMathLib.h>
#include <UnigineNode.h>
#include <UnigineWorld.h>
#include <editor/UnigineSelection.h>
#include <editor/UnigineSelector.h>

#include <QJsonObject>
#include <QRandomGenerator>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace LogicGraph
{

// ---- LerpNodeModel ----

unsigned int LerpNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 3 : 1;
}

QtNodes::NodeDataType LerpNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString LerpNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Out");
	switch (portIndex)
	{
	case 0: return QStringLiteral("A");
	case 1: return QStringLiteral("B");
	case 2: return QStringLiteral("T");
	default: return {};
	}
}

void LerpNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0) m_a = f;
	else if (portIndex == 1) m_b = f;
	else if (portIndex == 2) m_t = f;
	compute();
}

void LerpNodeModel::compute()
{
	auto a = m_a.lock();
	auto b = m_b.lock();
	if (!a || !b)
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
		return;
	}
	const double t = m_t.lock() ? m_t.lock()->value() : 0.5;
	m_result = std::make_shared<FloatData>(a->value() + (b->value() - a->value()) * t);
	Q_EMIT dataUpdated(0);
}

// ---- RemapNodeModel ----

unsigned int RemapNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 5 : 1;
}

QtNodes::NodeDataType RemapNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString RemapNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Out");
	switch (portIndex)
	{
	case 0: return QStringLiteral("Value");
	case 1: return QStringLiteral("In Min");
	case 2: return QStringLiteral("In Max");
	case 3: return QStringLiteral("Out Min");
	case 4: return QStringLiteral("Out Max");
	default: return {};
	}
}

void RemapNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	if (portIndex < 5)
		m_in[portIndex] = std::dynamic_pointer_cast<FloatData>(data);
	compute();
}

void RemapNodeModel::compute()
{
	auto val = m_in[0].lock();
	if (!val)
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
		return;
	}
	const double inMin = m_in[1].lock() ? m_in[1].lock()->value() : 0.0;
	const double inMax = m_in[2].lock() ? m_in[2].lock()->value() : 1.0;
	const double outMin = m_in[3].lock() ? m_in[3].lock()->value() : 0.0;
	const double outMax = m_in[4].lock() ? m_in[4].lock()->value() : 100.0;

	if (std::abs(inMax - inMin) < 1e-12)
	{
		m_result.reset();
		setValidationState({QtNodes::NodeValidationState::State::Error, QStringLiteral("InMin == InMax")});
		Q_EMIT dataInvalidated(0);
		return;
	}
	const double t = (val->value() - inMin) / (inMax - inMin);
	m_result = std::make_shared<FloatData>(outMin + t * (outMax - outMin));
	setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	Q_EMIT dataUpdated(0);
}

// ---- MathFuncNodeModel ----

unsigned int MathFuncNodeModel::nPorts(QtNodes::PortType) const
{
	return 1;
}

QtNodes::NodeDataType MathFuncNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString MathFuncNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? QStringLiteral("X") : QStringLiteral("Out");
}

void MathFuncNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_x = std::dynamic_pointer_cast<FloatData>(data);
	compute();
}

QWidget *MathFuncNodeModel::embeddedWidget()
{
	if (!m_combo)
	{
		m_combo = new QComboBox();
		m_combo->addItems({
			QStringLiteral("Sin"),
			QStringLiteral("Cos"),
			QStringLiteral("Tan"),
			QStringLiteral("Abs"),
			QStringLiteral("Sqrt"),
			QStringLiteral("Floor"),
			QStringLiteral("Ceil"),
			QStringLiteral("Round"),
			QStringLiteral("Negate (-x)")
		});
		m_combo->setCurrentIndex(m_funcIndex);
		connect(m_combo, &QComboBox::currentIndexChanged, this, [this](int idx) {
			m_funcIndex = idx;
			compute();
		});
	}
	return m_combo;
}

QJsonObject MathFuncNodeModel::save() const
{
	QJsonObject j = NodeDelegateModel::save();
	j[QStringLiteral("func")] = m_funcIndex;
	return j;
}

void MathFuncNodeModel::load(QJsonObject const &p)
{
	m_funcIndex = p[QStringLiteral("func")].toInt(0);
	if (m_combo)
	{
		const bool prev = m_combo->blockSignals(true);
		m_combo->setCurrentIndex(m_funcIndex);
		m_combo->blockSignals(prev);
	}
	compute();
}

void MathFuncNodeModel::compute()
{
	auto x = m_x.lock();
	if (!x)
	{
		m_result.reset();
		Q_EMIT dataInvalidated(0);
		return;
	}
	const double v = x->value();
	double out = 0.0;
	switch (m_funcIndex)
	{
	case 0: out = std::sin(v); break;
	case 1: out = std::cos(v); break;
	case 2: out = std::tan(v); break;
	case 3: out = std::abs(v); break;
	case 4:
		if (v < 0.0)
		{
			m_result.reset();
			setValidationState({QtNodes::NodeValidationState::State::Error, QStringLiteral("Sqrt of negative")});
			Q_EMIT dataInvalidated(0);
			return;
		}
		out = std::sqrt(v);
		break;
	case 5: out = std::floor(v); break;
	case 6: out = std::ceil(v); break;
	case 7: out = std::round(v); break;
	case 8: out = -v; break;
	default: break;
	}
	setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	m_result = std::make_shared<FloatData>(out);
	Q_EMIT dataUpdated(0);
}

// ---- MinMaxNodeModel ----

unsigned int MinMaxNodeModel::nPorts(QtNodes::PortType) const
{
	return 2;
}

QtNodes::NodeDataType MinMaxNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString MinMaxNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
		return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
	return portIndex == 0 ? QStringLiteral("Min") : QStringLiteral("Max");
}

std::shared_ptr<QtNodes::NodeData> MinMaxNodeModel::outData(QtNodes::PortIndex port)
{
	return port == 0 ? m_min : m_max;
}

void MinMaxNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0) m_a = f;
	else m_b = f;
	compute();
}

void MinMaxNodeModel::compute()
{
	auto a = m_a.lock();
	auto b = m_b.lock();
	if (!a || !b)
	{
		m_min.reset();
		m_max.reset();
		Q_EMIT dataInvalidated(0);
		Q_EMIT dataInvalidated(1);
		return;
	}
	m_min = std::make_shared<FloatData>(std::min(a->value(), b->value()));
	m_max = std::make_shared<FloatData>(std::max(a->value(), b->value()));
	Q_EMIT dataUpdated(0);
	Q_EMIT dataUpdated(1);
}

// ---- RandomFloatNodeModel ----

RandomFloatNodeModel::RandomFloatNodeModel()
{
	roll();
}

unsigned int RandomFloatNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 2 : 1;
}

QtNodes::NodeDataType RandomFloatNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString RandomFloatNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out)
		return QStringLiteral("Value");
	return portIndex == 0 ? QStringLiteral("Min") : QStringLiteral("Max");
}

void RandomFloatNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	if (portIndex == 0) m_min = f;
	else m_max = f;
	roll();
}

QWidget *RandomFloatNodeModel::embeddedWidget()
{
	if (!m_button)
	{
		m_button = new QPushButton(QStringLiteral("Roll"));
		connect(m_button, &QPushButton::clicked, this, &RandomFloatNodeModel::roll);
	}
	return m_button;
}

void RandomFloatNodeModel::roll()
{
	const double lo = m_min.lock() ? m_min.lock()->value() : 0.0;
	const double hi = m_max.lock() ? m_max.lock()->value() : 1.0;
	const double u = QRandomGenerator::global()->generateDouble();
	m_result = std::make_shared<FloatData>(lo + u * (hi - lo));
	Q_EMIT dataUpdated(0);
}

// ---- Vec3 Operations ----

unsigned int Vec3AddNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 2 : 1; }
QtNodes::NodeDataType Vec3AddNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const { return Vec3Data().type(); }
QString Vec3AddNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out) return QStringLiteral("Out");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}
void Vec3AddNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto v = std::dynamic_pointer_cast<Vec3Data>(data);
	if (portIndex == 0) m_a = v; else m_b = v;
	compute();
}
void Vec3AddNodeModel::compute()
{
	auto a = m_a.lock(); auto b = m_b.lock();
	if (a && b)
	{
		m_result = std::make_shared<Vec3Data>(a->x() + b->x(), a->y() + b->y(), a->z() + b->z());
		Q_EMIT dataUpdated(0);
	}
	else { m_result.reset(); Q_EMIT dataInvalidated(0); }
}

unsigned int Vec3SubtractNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 2 : 1; }
QtNodes::NodeDataType Vec3SubtractNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const { return Vec3Data().type(); }
QString Vec3SubtractNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out) return QStringLiteral("Out");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}
void Vec3SubtractNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto v = std::dynamic_pointer_cast<Vec3Data>(data);
	if (portIndex == 0) m_a = v; else m_b = v;
	compute();
}
void Vec3SubtractNodeModel::compute()
{
	auto a = m_a.lock(); auto b = m_b.lock();
	if (a && b)
	{
		m_result = std::make_shared<Vec3Data>(a->x() - b->x(), a->y() - b->y(), a->z() - b->z());
		Q_EMIT dataUpdated(0);
	}
	else { m_result.reset(); Q_EMIT dataInvalidated(0); }
}

unsigned int Vec3ScaleNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 2 : 1; }
QtNodes::NodeDataType Vec3ScaleNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In && portIndex == 1) return FloatData().type();
	return Vec3Data().type();
}
QString Vec3ScaleNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out) return QStringLiteral("Out");
	return portIndex == 0 ? QStringLiteral("Vec3") : QStringLiteral("Scale");
}
void Vec3ScaleNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	if (portIndex == 0) m_v = std::dynamic_pointer_cast<Vec3Data>(data);
	else m_s = std::dynamic_pointer_cast<FloatData>(data);
	compute();
}
void Vec3ScaleNodeModel::compute()
{
	auto v = m_v.lock();
	if (!v) { m_result.reset(); Q_EMIT dataInvalidated(0); return; }
	const double s = m_s.lock() ? m_s.lock()->value() : 1.0;
	m_result = std::make_shared<Vec3Data>(v->x() * s, v->y() * s, v->z() * s);
	Q_EMIT dataUpdated(0);
}

unsigned int Vec3LengthNormNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 1 : 2; }
QtNodes::NodeDataType Vec3LengthNormNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out && portIndex == 0) return FloatData().type();
	return Vec3Data().type();
}
QString Vec3LengthNormNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In) return QStringLiteral("Vec3");
	return portIndex == 0 ? QStringLiteral("Length") : QStringLiteral("Norm");
}
std::shared_ptr<QtNodes::NodeData> Vec3LengthNormNodeModel::outData(QtNodes::PortIndex port)
{
	return port == 0 ? std::static_pointer_cast<QtNodes::NodeData>(m_len) : std::static_pointer_cast<QtNodes::NodeData>(m_norm);
}
void Vec3LengthNormNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	if (auto v = std::dynamic_pointer_cast<Vec3Data>(data))
	{
		const double len = std::sqrt(v->x() * v->x() + v->y() * v->y() + v->z() * v->z());
		m_len = std::make_shared<FloatData>(len);
		if (len > 1e-12)
			m_norm = std::make_shared<Vec3Data>(v->x() / len, v->y() / len, v->z() / len);
		else
			m_norm = std::make_shared<Vec3Data>(0.0, 0.0, 0.0);
		Q_EMIT dataUpdated(0);
		Q_EMIT dataUpdated(1);
	}
	else
	{
		m_len.reset(); m_norm.reset();
		Q_EMIT dataInvalidated(0); Q_EMIT dataInvalidated(1);
	}
}

unsigned int Vec3DistanceNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 2 : 1; }
QtNodes::NodeDataType Vec3DistanceNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? Vec3Data().type() : FloatData().type();
}
QString Vec3DistanceNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out) return QStringLiteral("Dist");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}
void Vec3DistanceNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto v = std::dynamic_pointer_cast<Vec3Data>(data);
	if (portIndex == 0) m_a = v; else m_b = v;
	compute();
}
void Vec3DistanceNodeModel::compute()
{
	auto a = m_a.lock(); auto b = m_b.lock();
	if (a && b)
	{
		const double dx = a->x() - b->x(), dy = a->y() - b->y(), dz = a->z() - b->z();
		m_result = std::make_shared<FloatData>(std::sqrt(dx * dx + dy * dy + dz * dz));
		Q_EMIT dataUpdated(0);
	}
	else { m_result.reset(); Q_EMIT dataInvalidated(0); }
}

unsigned int Vec3LerpNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 3 : 1; }
QtNodes::NodeDataType Vec3LerpNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In && portIndex == 2) return FloatData().type();
	return Vec3Data().type();
}
QString Vec3LerpNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out) return QStringLiteral("Out");
	switch (portIndex) { case 0: return QStringLiteral("A"); case 1: return QStringLiteral("B"); default: return QStringLiteral("T"); }
}
void Vec3LerpNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	if (portIndex == 0) m_a = std::dynamic_pointer_cast<Vec3Data>(data);
	else if (portIndex == 1) m_b = std::dynamic_pointer_cast<Vec3Data>(data);
	else m_t = std::dynamic_pointer_cast<FloatData>(data);
	compute();
}
void Vec3LerpNodeModel::compute()
{
	auto a = m_a.lock(); auto b = m_b.lock();
	if (!a || !b) { m_result.reset(); Q_EMIT dataInvalidated(0); return; }
	const double t = m_t.lock() ? m_t.lock()->value() : 0.5;
	m_result = std::make_shared<Vec3Data>(
		a->x() + (b->x() - a->x()) * t,
		a->y() + (b->y() - a->y()) * t,
		a->z() + (b->z() - a->z()) * t);
	Q_EMIT dataUpdated(0);
}

// ---- String / Conversion ----

QtNodes::NodeDataType FloatToStringNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? FloatData().type() : StringData().type();
}
QString FloatToStringNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? QStringLiteral("Float") : QStringLiteral("Text");
}
void FloatToStringNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	if (auto f = std::dynamic_pointer_cast<FloatData>(data))
	{
		m_out = std::make_shared<StringData>(f->toDisplayString());
		Q_EMIT dataUpdated(0);
	}
	else { m_out.reset(); Q_EMIT dataInvalidated(0); }
}

QtNodes::NodeDataType Vec3ToStringNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? Vec3Data().type() : StringData().type();
}
QString Vec3ToStringNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex) const
{
	return portType == QtNodes::PortType::In ? QStringLiteral("Vec3") : QStringLiteral("Text");
}
void Vec3ToStringNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	if (auto v = std::dynamic_pointer_cast<Vec3Data>(data))
	{
		m_out = std::make_shared<StringData>(v->toDisplayString());
		Q_EMIT dataUpdated(0);
	}
	else { m_out.reset(); Q_EMIT dataInvalidated(0); }
}

unsigned int StringConcatNodeModel::nPorts(QtNodes::PortType portType) const { return portType == QtNodes::PortType::In ? 2 : 1; }
QString StringConcatNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::Out) return QStringLiteral("Result");
	return portIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
}
void StringConcatNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	auto s = std::dynamic_pointer_cast<StringData>(data);
	if (portIndex == 0) m_a = s; else m_b = s;
	compute();
}
QWidget *StringConcatNodeModel::embeddedWidget()
{
	if (!m_sepEdit)
	{
		m_sepEdit = new QLineEdit(m_separator);
		m_sepEdit->setPlaceholderText(QStringLiteral("separator"));
		m_sepEdit->setFixedWidth(72);
		connect(m_sepEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_separator = t;
			compute();
		});
	}
	return m_sepEdit;
}
QJsonObject StringConcatNodeModel::save() const
{
	QJsonObject j = NodeDelegateModel::save();
	j[QStringLiteral("sep")] = m_separator;
	return j;
}
void StringConcatNodeModel::load(QJsonObject const &p)
{
	m_separator = p[QStringLiteral("sep")].toString(QStringLiteral(" "));
	if (m_sepEdit)
	{
		const bool prev = m_sepEdit->blockSignals(true);
		m_sepEdit->setText(m_separator);
		m_sepEdit->blockSignals(prev);
	}
	compute();
}
void StringConcatNodeModel::compute()
{
	auto a = m_a.lock(); auto b = m_b.lock();
	if (!a && !b) { m_out.reset(); Q_EMIT dataInvalidated(0); return; }
	const QString sa = a ? a->value() : QString();
	const QString sb = b ? b->value() : QString();
	m_out = std::make_shared<StringData>(sa + m_separator + sb);
	Q_EMIT dataUpdated(0);
}

// ---- Extended UNIGINE Scene Nodes ----

void SetNodeScaleModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_scale = std::dynamic_pointer_cast<Vec3Data>(data);
}
QWidget *SetNodeScaleModel::embeddedWidget()
{
	if (!m_btn)
	{
		m_btn = new QPushButton(QStringLiteral("Apply Scale"));
		connect(m_btn, &QPushButton::clicked, this, &SetNodeScaleModel::applyScale);
	}
	return m_btn;
}
void SetNodeScaleModel::applyScale()
{
	auto sc = m_scale.lock();
	if (!sc) { setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("Connect Vec3 scale")}); return; }
	const auto *sel = UnigineEditor::Selection::getSelectorNodes();
	if (!sel || sel->empty()) { setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("No node selected")}); return; }

	const Unigine::Math::vec3 s(static_cast<float>(sc->x()), static_cast<float>(sc->y()), static_cast<float>(sc->z()));
	for (const Unigine::NodePtr &node : sel->getNodes())
	{
		if (node) node->setWorldScale(s);
	}
	setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	Unigine::Log::message("[LogicGraph] Applied scale (%.2f, %.2f, %.2f) to %d node(s).\n", s.x, s.y, s.z, sel->size());
}

void SetNodeEnabledModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_enabled = std::dynamic_pointer_cast<BoolData>(data);
}
QWidget *SetNodeEnabledModel::embeddedWidget()
{
	if (!m_btn)
	{
		m_btn = new QPushButton(QStringLiteral("Apply Enabled"));
		connect(m_btn, &QPushButton::clicked, this, &SetNodeEnabledModel::applyEnabled);
	}
	return m_btn;
}
void SetNodeEnabledModel::applyEnabled()
{
	auto en = m_enabled.lock();
	if (!en) { setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("Connect Bool")}); return; }
	const auto *sel = UnigineEditor::Selection::getSelectorNodes();
	if (!sel || sel->empty()) { setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("No node selected")}); return; }

	for (const Unigine::NodePtr &node : sel->getNodes())
	{
		if (node) node->setEnabled(en->value());
	}
	setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	Unigine::Log::message("[LogicGraph] Set enabled=%s on %d node(s).\n", en->value() ? "true" : "false", sel->size());
}

void RotateNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_angles = std::dynamic_pointer_cast<Vec3Data>(data);
}
QWidget *RotateNodeModel::embeddedWidget()
{
	if (!m_btn)
	{
		m_btn = new QPushButton(QStringLiteral("Rotate Selected"));
		connect(m_btn, &QPushButton::clicked, this, &RotateNodeModel::applyRotation);
	}
	return m_btn;
}
void RotateNodeModel::applyRotation()
{
	auto ang = m_angles.lock();
	if (!ang) { setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("Connect Vec3 degrees")}); return; }
	const auto *sel = UnigineEditor::Selection::getSelectorNodes();
	if (!sel || sel->empty()) { setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("No node selected")}); return; }

	for (const Unigine::NodePtr &node : sel->getNodes())
	{
		if (node)
			node->worldRotate(static_cast<float>(ang->x()), static_cast<float>(ang->y()), static_cast<float>(ang->z()));
	}
	setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	Unigine::Log::message("[LogicGraph] Rotated %d node(s) by (%.1f, %.1f, %.1f) deg.\n",
		sel->size(), ang->x(), ang->y(), ang->z());
}

unsigned int FindNodeByNameModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 3; // Out: Found(Bool), Pos(Vec3), Scale(Vec3)
}
QtNodes::NodeDataType FindNodeByNameModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In) return StringData().type();
	return portIndex == 0 ? BoolData().type() : Vec3Data().type();
}
QString FindNodeByNameModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In) return QStringLiteral("Name");
	switch (portIndex)
	{
	case 0: return QStringLiteral("Found");
	case 1: return QStringLiteral("World Pos");
	case 2: return QStringLiteral("Scale");
	default: return {};
	}
}
std::shared_ptr<QtNodes::NodeData> FindNodeByNameModel::outData(QtNodes::PortIndex port)
{
	if (port == 0) return m_found;
	if (port == 1) return m_pos;
	if (port == 2) return m_scale;
	return nullptr;
}
void FindNodeByNameModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_nameIn = std::dynamic_pointer_cast<StringData>(data);
	lookup();
}
QWidget *FindNodeByNameModel::embeddedWidget()
{
	if (!m_container)
	{
		m_container = new QWidget();
		auto *layout = new QVBoxLayout(m_container);
		layout->setContentsMargins(2, 2, 2, 2);
		layout->setSpacing(4);

		m_status = new QLabel(QStringLiteral("Connect Name"), m_container);
		m_status->setAlignment(Qt::AlignCenter);
		m_status->setStyleSheet(QStringLiteral("QLabel { color: #b6c0d0; font-size: 10px; }"));
		auto *btn = new QPushButton(QStringLiteral("Find in World"), m_container);
		connect(btn, &QPushButton::clicked, this, &FindNodeByNameModel::lookup);

		layout->addWidget(m_status);
		layout->addWidget(btn);
	}
	return m_container;
}
void FindNodeByNameModel::lookup()
{
	auto name = m_nameIn.lock();
	if (!name || name->value().trimmed().isEmpty())
	{
		m_found = std::make_shared<BoolData>(false);
		m_pos.reset();
		m_scale.reset();
		if (m_status) m_status->setText(QStringLiteral("No name"));
		Q_EMIT dataUpdated(0); Q_EMIT dataInvalidated(1); Q_EMIT dataInvalidated(2);
		return;
	}

	const Unigine::NodePtr node = Unigine::World::getNodeByName(name->value().toUtf8().constData());
	if (node)
	{
		const Unigine::Math::Vec3 p = node->getWorldPosition();
		const Unigine::Math::vec3 s = node->getWorldScale();
		m_found = std::make_shared<BoolData>(true);
		m_pos = std::make_shared<Vec3Data>(static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z));
		m_scale = std::make_shared<Vec3Data>(static_cast<double>(s.x), static_cast<double>(s.y), static_cast<double>(s.z));
		if (m_status) m_status->setText(QStringLiteral("Found!"));
		Q_EMIT dataUpdated(0); Q_EMIT dataUpdated(1); Q_EMIT dataUpdated(2);
	}
	else
	{
		m_found = std::make_shared<BoolData>(false);
		m_pos.reset();
		m_scale.reset();
		if (m_status) m_status->setText(QStringLiteral("Not found"));
		Q_EMIT dataUpdated(0); Q_EMIT dataInvalidated(1); Q_EMIT dataInvalidated(2);
	}
}

} // namespace LogicGraph
