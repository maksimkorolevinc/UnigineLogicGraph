#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

#include <QLabel>
#include <QPushButton>

namespace LogicGraph
{

class DisplayFloatNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Display Float"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Display Float"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

private:
	QString m_text = QStringLiteral("—");
	QLabel *m_label = nullptr;
};

class DisplayBoolNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Display Bool"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Display Bool"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

private:
	QString m_text = QStringLiteral("—");
	QLabel *m_label = nullptr;
};

class DisplayVec3NodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Display Vec3"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Display Vec3"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

private:
	QString m_text = QStringLiteral("—");
	QLabel *m_label = nullptr;
};

class LogToConsoleNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Log to UNIGINE Console"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Log to Console"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	void executeLog();

private:
	std::weak_ptr<StringData> m_message;
	QPushButton *m_button = nullptr;
};

class SelectedNodeInfoModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	SelectedNodeInfoModel();

	static QString Name() { return QStringLiteral("Get Selected Node"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Selected UNIGINE Node"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}
	QWidget *embeddedWidget() override;

public Q_SLOTS:
	void refreshFromSelection();

private:
	std::shared_ptr<StringData> m_nodeName;
	std::shared_ptr<Vec3Data> m_worldPos;
	QWidget *m_container = nullptr;
	QLabel *m_statusLabel = nullptr;
};

class SetNodePositionModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Set Selected Node Position"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Set Node Position"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	void applyPosition();

private:
	std::weak_ptr<Vec3Data> m_position;
	QPushButton *m_applyButton = nullptr;
};

} // namespace LogicGraph
