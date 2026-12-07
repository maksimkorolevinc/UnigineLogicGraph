#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

#include <QComboBox>

namespace LogicGraph
{

class CompareFloatNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Compare Float"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Compare"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

private:
	void compute();

	int m_opIndex = 0; // 0:==, 1:!=, 2:<, 3:<=, 4:>, 5:>=
	QComboBox *m_combo = nullptr;
	std::weak_ptr<FloatData> m_lhs;
	std::weak_ptr<FloatData> m_rhs;
	std::shared_ptr<BoolData> m_result;
};

class LogicAndNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Logic AND"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("AND"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<BoolData> m_lhs;
	std::weak_ptr<BoolData> m_rhs;
	std::shared_ptr<BoolData> m_result;
};

class LogicOrNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Logic OR"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("OR"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<BoolData> m_lhs;
	std::weak_ptr<BoolData> m_rhs;
	std::shared_ptr<BoolData> m_result;
};

class LogicNotNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Logic NOT"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("NOT"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	std::shared_ptr<BoolData> m_result;
};

class SelectFloatNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Branch (Select Float)"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Select Float"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override { return nullptr; }

private:
	void compute();
	std::weak_ptr<BoolData> m_condition;
	std::weak_ptr<FloatData> m_trueValue;
	std::weak_ptr<FloatData> m_falseValue;
	std::shared_ptr<FloatData> m_result;
};

} // namespace LogicGraph
