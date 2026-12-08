#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace LogicGraph
{

// ---- Math ----

class LerpNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Lerp (Float)"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Lerp"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<FloatData> m_a, m_b, m_t;
	std::shared_ptr<FloatData> m_result;
};

class RemapNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Remap Range"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Remap"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<FloatData> m_in[5];
	std::shared_ptr<FloatData> m_result;
};

class MathFuncNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Math Function"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Math Func"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	void compute();
	int m_funcIndex = 0; // Sin, Cos, Tan, Abs, Sqrt, Floor, Ceil, Round, Negate
	QComboBox *m_combo = nullptr;
	std::weak_ptr<FloatData> m_x;
	std::shared_ptr<FloatData> m_result;
};

class MinMaxNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Min / Max"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Min / Max"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<FloatData> m_a, m_b;
	std::shared_ptr<FloatData> m_min, m_max;
};

class RandomFloatNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	RandomFloatNodeModel();
	static QString Name() { return QStringLiteral("Random Float"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Random Float"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

public Q_SLOTS:
	void roll();

private:
	std::weak_ptr<FloatData> m_min, m_max;
	std::shared_ptr<FloatData> m_result;
	QPushButton *m_button = nullptr;
};

// ---- Vector (Vec3) ----

class Vec3AddNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Add"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 Add"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<Vec3Data> m_a, m_b;
	std::shared_ptr<Vec3Data> m_result;
};

class Vec3SubtractNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Subtract"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 Subtract"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<Vec3Data> m_a, m_b;
	std::shared_ptr<Vec3Data> m_result;
};

class Vec3ScaleNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Scale"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 Scale"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<Vec3Data> m_v;
	std::weak_ptr<FloatData> m_s;
	std::shared_ptr<Vec3Data> m_result;
};

class Vec3LengthNormNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Length & Normalize"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 Length / Norm"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	std::shared_ptr<FloatData> m_len;
	std::shared_ptr<Vec3Data> m_norm;
};

class Vec3DistanceNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Distance"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 Distance"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<Vec3Data> m_a, m_b;
	std::shared_ptr<FloatData> m_result;
};

class Vec3LerpNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Lerp"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 Lerp"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_result; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<Vec3Data> m_a, m_b;
	std::weak_ptr<FloatData> m_t;
	std::shared_ptr<Vec3Data> m_result;
};

// ---- String / Conversion ----

class FloatToStringNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Float to String"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Float -> String"); }

	unsigned int nPorts(QtNodes::PortType) const override { return 1; }
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_out; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	std::shared_ptr<StringData> m_out;
};

class Vec3ToStringNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 to String"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3 -> String"); }

	unsigned int nPorts(QtNodes::PortType) const override { return 1; }
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_out; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	std::shared_ptr<StringData> m_out;
};

class StringConcatNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("String Concat"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Concat Strings"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType, QtNodes::PortIndex) const override { return StringData().type(); }
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return m_out; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	void compute();
	QString m_separator = QStringLiteral(" ");
	QLineEdit *m_sepEdit = nullptr;
	std::weak_ptr<StringData> m_a, m_b;
	std::shared_ptr<StringData> m_out;
};

// ---- Extended UNIGINE Scene Nodes ----

class SetNodeScaleModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Set Selected Node Scale"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Set Node Scale"); }

	unsigned int nPorts(QtNodes::PortType portType) const override { return portType == QtNodes::PortType::In ? 1 : 0; }
	QtNodes::NodeDataType dataType(QtNodes::PortType, QtNodes::PortIndex) const override { return Vec3Data().type(); }
	QString portCaption(QtNodes::PortType, QtNodes::PortIndex) const override { return QStringLiteral("Scale"); }
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex) override;
	QWidget *embeddedWidget() override;

	void applyScale();

private:
	std::weak_ptr<Vec3Data> m_scale;
	QPushButton *m_btn = nullptr;
};

class SetNodeEnabledModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Set Selected Node Enabled"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Set Node Enabled"); }

	unsigned int nPorts(QtNodes::PortType portType) const override { return portType == QtNodes::PortType::In ? 1 : 0; }
	QtNodes::NodeDataType dataType(QtNodes::PortType, QtNodes::PortIndex) const override { return BoolData().type(); }
	QString portCaption(QtNodes::PortType, QtNodes::PortIndex) const override { return QStringLiteral("Enabled"); }
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex) override;
	QWidget *embeddedWidget() override;

	void applyEnabled();

private:
	std::weak_ptr<BoolData> m_enabled;
	QPushButton *m_btn = nullptr;
};

class RotateNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Rotate Selected Node"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Rotate Node (Deg)"); }

	unsigned int nPorts(QtNodes::PortType portType) const override { return portType == QtNodes::PortType::In ? 1 : 0; }
	QtNodes::NodeDataType dataType(QtNodes::PortType, QtNodes::PortIndex) const override { return Vec3Data().type(); }
	QString portCaption(QtNodes::PortType, QtNodes::PortIndex) const override { return QStringLiteral("Angles"); }
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex) override;
	QWidget *embeddedWidget() override;

	void applyRotation();

private:
	std::weak_ptr<Vec3Data> m_angles;
	QPushButton *m_btn = nullptr;
};

class FindNodeByNameModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Find Node by Name"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Find Node by Name"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex) override;
	QWidget *embeddedWidget() override;

public Q_SLOTS:
	void lookup();

private:
	std::weak_ptr<StringData> m_nameIn;
	std::shared_ptr<BoolData> m_found;
	std::shared_ptr<Vec3Data> m_pos;
	std::shared_ptr<Vec3Data> m_scale;
	QWidget *m_container = nullptr;
	QLabel *m_status = nullptr;
};

} // namespace LogicGraph
