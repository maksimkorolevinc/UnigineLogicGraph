#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

namespace LogicGraph
{

class BinaryFloatOpModel : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

protected:
	virtual void compute() = 0;

	std::weak_ptr<FloatData> m_lhs;
	std::weak_ptr<FloatData> m_rhs;
	std::shared_ptr<FloatData> m_result;
};

class AddNodeModel final : public BinaryFloatOpModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Add"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Add (A + B)"); }

protected:
	void compute() override;
};

class SubtractNodeModel final : public BinaryFloatOpModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Subtract"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Subtract (A - B)"); }

protected:
	void compute() override;
};

class MultiplyNodeModel final : public BinaryFloatOpModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Multiply"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Multiply (A * B)"); }

protected:
	void compute() override;
};

class DivideNodeModel final : public BinaryFloatOpModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Divide"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Divide (A / B)"); }

protected:
	void compute() override;
};

class ClampNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Clamp"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Clamp"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();

	std::weak_ptr<FloatData> m_value;
	std::weak_ptr<FloatData> m_min;
	std::weak_ptr<FloatData> m_max;
	std::shared_ptr<FloatData> m_result;
};

class MakeVec3NodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Make Vec3"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Make Vec3"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();

	std::weak_ptr<FloatData> m_x;
	std::weak_ptr<FloatData> m_y;
	std::weak_ptr<FloatData> m_z;
	std::shared_ptr<Vec3Data> m_result;
};

class BreakVec3NodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Break Vec3"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Break Vec3"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	std::shared_ptr<FloatData> m_x;
	std::shared_ptr<FloatData> m_y;
	std::shared_ptr<FloatData> m_z;
};

} // namespace LogicGraph
