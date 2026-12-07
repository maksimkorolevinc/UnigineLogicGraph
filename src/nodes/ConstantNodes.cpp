#include "ConstantNodes.h"

#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>

namespace LogicGraph
{

// ---- FloatConstantModel ----

unsigned int FloatConstantModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType FloatConstantModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString FloatConstantModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Value");
}

std::shared_ptr<QtNodes::NodeData> FloatConstantModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<FloatData>(m_value);
}

QWidget *FloatConstantModel::embeddedWidget()
{
	if (!m_spinBox)
	{
		m_spinBox = new QDoubleSpinBox();
		m_spinBox->setRange(-1e9, 1e9);
		m_spinBox->setDecimals(4);
		m_spinBox->setSingleStep(0.1);
		m_spinBox->setValue(m_value);
		m_spinBox->setMinimumWidth(96);

		connect(m_spinBox, &QDoubleSpinBox::valueChanged, this, [this](double v) {
			m_value = v;
			Q_EMIT dataUpdated(0);
		});
	}
	return m_spinBox;
}

QJsonObject FloatConstantModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("value")] = m_value;
	return json;
}

void FloatConstantModel::load(QJsonObject const &p)
{
	m_value = p[QStringLiteral("value")].toDouble(0.0);
	if (m_spinBox)
	{
		const bool prev = m_spinBox->blockSignals(true);
		m_spinBox->setValue(m_value);
		m_spinBox->blockSignals(prev);
	}
	Q_EMIT dataUpdated(0);
}

// ---- IntConstantModel ----

unsigned int IntConstantModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType IntConstantModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return IntData().type();
}

QString IntConstantModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Value");
}

std::shared_ptr<QtNodes::NodeData> IntConstantModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<IntData>(m_value);
}

QWidget *IntConstantModel::embeddedWidget()
{
	if (!m_spinBox)
	{
		m_spinBox = new QSpinBox();
		m_spinBox->setRange(-1000000000, 1000000000);
		m_spinBox->setValue(m_value);
		m_spinBox->setMinimumWidth(84);

		connect(m_spinBox, &QSpinBox::valueChanged, this, [this](int v) {
			m_value = v;
			Q_EMIT dataUpdated(0);
		});
	}
	return m_spinBox;
}

QJsonObject IntConstantModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("value")] = m_value;
	return json;
}

void IntConstantModel::load(QJsonObject const &p)
{
	m_value = p[QStringLiteral("value")].toInt(0);
	if (m_spinBox)
	{
		const bool prev = m_spinBox->blockSignals(true);
		m_spinBox->setValue(m_value);
		m_spinBox->blockSignals(prev);
	}
	Q_EMIT dataUpdated(0);
}

// ---- BoolConstantModel ----

unsigned int BoolConstantModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType BoolConstantModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return BoolData().type();
}

QString BoolConstantModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Value");
}

std::shared_ptr<QtNodes::NodeData> BoolConstantModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<BoolData>(m_value);
}

QWidget *BoolConstantModel::embeddedWidget()
{
	if (!m_checkBox)
	{
		m_checkBox = new QCheckBox(QStringLiteral("Enabled"));
		m_checkBox->setChecked(m_value);

		connect(m_checkBox, &QCheckBox::toggled, this, [this](bool checked) {
			m_value = checked;
			Q_EMIT dataUpdated(0);
		});
	}
	return m_checkBox;
}

QJsonObject BoolConstantModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("value")] = m_value;
	return json;
}

void BoolConstantModel::load(QJsonObject const &p)
{
	m_value = p[QStringLiteral("value")].toBool(false);
	if (m_checkBox)
	{
		const bool prev = m_checkBox->blockSignals(true);
		m_checkBox->setChecked(m_value);
		m_checkBox->blockSignals(prev);
	}
	Q_EMIT dataUpdated(0);
}

// ---- StringConstantModel ----

unsigned int StringConstantModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType StringConstantModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return StringData().type();
}

QString StringConstantModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Text");
}

std::shared_ptr<QtNodes::NodeData> StringConstantModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<StringData>(m_value);
}

QWidget *StringConstantModel::embeddedWidget()
{
	if (!m_lineEdit)
	{
		m_lineEdit = new QLineEdit(m_value);
		m_lineEdit->setPlaceholderText(QStringLiteral("Enter text..."));
		m_lineEdit->setMinimumWidth(120);

		connect(m_lineEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
			m_value = text;
			Q_EMIT dataUpdated(0);
		});
	}
	return m_lineEdit;
}

QJsonObject StringConstantModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("value")] = m_value;
	return json;
}

void StringConstantModel::load(QJsonObject const &p)
{
	m_value = p[QStringLiteral("value")].toString();
	if (m_lineEdit)
	{
		const bool prev = m_lineEdit->blockSignals(true);
		m_lineEdit->setText(m_value);
		m_lineEdit->blockSignals(prev);
	}
	Q_EMIT dataUpdated(0);
}

// ---- Vec3ConstantModel ----

unsigned int Vec3ConstantModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType Vec3ConstantModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return Vec3Data().type();
}

QString Vec3ConstantModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("XYZ");
}

std::shared_ptr<QtNodes::NodeData> Vec3ConstantModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<Vec3Data>(m_x, m_y, m_z);
}

QWidget *Vec3ConstantModel::embeddedWidget()
{
	if (!m_container)
	{
		m_container = new QWidget();
		auto *layout = new QHBoxLayout(m_container);
		layout->setContentsMargins(2, 2, 2, 2);
		layout->setSpacing(4);

		auto makeSpin = [&](const QString &axis, double initial, double &target) {
			auto *lbl = new QLabel(axis, m_container);
			auto *spin = new QDoubleSpinBox(m_container);
			spin->setRange(-1e6, 1e6);
			spin->setDecimals(2);
			spin->setSingleStep(0.25);
			spin->setValue(initial);
			spin->setFixedWidth(68);
			layout->addWidget(lbl);
			layout->addWidget(spin);
			connect(spin, &QDoubleSpinBox::valueChanged, this, [this, &target](double v) {
				target = v;
				Q_EMIT dataUpdated(0);
			});
			return spin;
		};

		m_spinX = makeSpin(QStringLiteral("X"), m_x, m_x);
		m_spinY = makeSpin(QStringLiteral("Y"), m_y, m_y);
		m_spinZ = makeSpin(QStringLiteral("Z"), m_z, m_z);
	}
	return m_container;
}

QJsonObject Vec3ConstantModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("x")] = m_x;
	json[QStringLiteral("y")] = m_y;
	json[QStringLiteral("z")] = m_z;
	return json;
}

void Vec3ConstantModel::load(QJsonObject const &p)
{
	m_x = p[QStringLiteral("x")].toDouble(0.0);
	m_y = p[QStringLiteral("y")].toDouble(0.0);
	m_z = p[QStringLiteral("z")].toDouble(0.0);

	auto setVal = [](QDoubleSpinBox *spin, double v) {
		if (!spin)
			return;
		const bool prev = spin->blockSignals(true);
		spin->setValue(v);
		spin->blockSignals(prev);
	};

	setVal(m_spinX, m_x);
	setVal(m_spinY, m_y);
	setVal(m_spinZ, m_z);
	Q_EMIT dataUpdated(0);
}

} // namespace LogicGraph
