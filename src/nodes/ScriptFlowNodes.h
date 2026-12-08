#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

#include <QLabel>
#include <QLineEdit>
#include <QString>

namespace LogicGraph
{

// Blueprint-style entry point for a C# method / UNIGINE Component event (Init, Update, etc.)
class MethodEntryNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Event / Method"); }
	QString name() const override { return Name(); }
	QString caption() const override;

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setSignature(const QString &methodName, const QString &paramsText = QString());
	const QString &methodName() const { return m_methodName; }
	const QString &paramsText() const { return m_paramsText; }

private:
	QString m_methodName = QStringLiteral("Update");
	QString m_paramsText;
	QLineEdit *m_edit = nullptr;
};

// Control-flow If/Else branch node with Exec in and True/False Exec out
class IfBranchNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Branch (If)"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Branch (If)"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setConditionText(const QString &cond);
	const QString &conditionText() const { return m_conditionText; }

private:
	QString m_conditionText = QStringLiteral("condition");
	QLineEdit *m_edit = nullptr;
	std::weak_ptr<BoolData> m_boolIn;
};

// Control-flow Loop node (for / while / foreach) with Exec in, Body Exec out, Completed Exec out
class LoopNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Loop (For / While)"); }
	QString name() const override { return Name(); }
	QString caption() const override;

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setLoop(const QString &kind, const QString &header);
	const QString &loopKind() const { return m_kind; }
	const QString &loopHeader() const { return m_header; }

private:
	QString m_kind = QStringLiteral("for");
	QString m_header = QStringLiteral("int i = 0; i < 10; i++");
	QLineEdit *m_edit = nullptr;
};

// Generic C# Statement / Function Call node with Exec in, optional Data in, Exec out
class StatementNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("C# Statement / Call"); }
	QString name() const override { return Name(); }
	QString caption() const override;

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setStatement(const QString &title, const QString &code);
	const QString &statementTitle() const { return m_title; }
	const QString &code() const { return m_code; }

private:
	QString m_title = QStringLiteral("Statement");
	QString m_code;
	QLineEdit *m_edit = nullptr;
};

// Return node terminating a branch
class ReturnNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("Return"); }
	QString name() const override { return Name(); }
	QString caption() const override { return QStringLiteral("Return"); }

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override { return nullptr; }
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setReturnExpression(const QString &expr);
	const QString &returnExpression() const { return m_expr; }

private:
	QString m_expr;
	QLineEdit *m_edit = nullptr;
};

// Class field / variable node created from C# fields
class ScriptVariableNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT
public:
	static QString Name() { return QStringLiteral("C# Variable"); }
	QString name() const override { return Name(); }
	QString caption() const override;

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex) override;
	void setInData(std::shared_ptr<QtNodes::NodeData>, QtNodes::PortIndex) override {}
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setVariable(const QString &varName, const QString &csType, const QString &initialValue, bool showInEditor);
	const QString &varName() const { return m_varName; }
	const QString &csType() const { return m_csType; }
	const QString &initialValue() const { return m_initialValue; }
	bool showInEditor() const { return m_showInEditor; }

private:
	QString m_varName = QStringLiteral("value");
	QString m_csType = QStringLiteral("float");
	QString m_initialValue = QStringLiteral("0");
	bool m_showInEditor = true;
	QLineEdit *m_edit = nullptr;
};

} // namespace LogicGraph
