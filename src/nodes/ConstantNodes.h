#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QSpinBox>

namespace LogicGraph
{

class FloatConstantModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Float Constant"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Float"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}

	QWidget *embeddedWidget() override;
	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	double m_value = 0.0;
	QDoubleSpinBox *m_spinBox = nullptr;
};

class IntConstantModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Int Constant"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Int"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}

	QWidget *embeddedWidget() override;
	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	int m_value = 0;
	QSpinBox *m_spinBox = nullptr;
};

class BoolConstantModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Bool Constant"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Bool"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}

	QWidget *embeddedWidget() override;
	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	bool m_value = false;
	QCheckBox *m_checkBox = nullptr;
};

class StringConstantModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("String Constant"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("String"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}

	QWidget *embeddedWidget() override;
	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	QString m_value;
	QLineEdit *m_lineEdit = nullptr;
};

class Vec3ConstantModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Vec3 Constant"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Vec3"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}

	QWidget *embeddedWidget() override;
	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	double m_x = 0.0;
	double m_y = 0.0;
	double m_z = 0.0;
	QWidget *m_container = nullptr;
	QDoubleSpinBox *m_spinX = nullptr;
	QDoubleSpinBox *m_spinY = nullptr;
	QDoubleSpinBox *m_spinZ = nullptr;
};

} // namespace LogicGraph
