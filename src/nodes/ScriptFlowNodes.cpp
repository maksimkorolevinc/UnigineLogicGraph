#include "ScriptFlowNodes.h"

#include <QJsonObject>

namespace LogicGraph
{

namespace
{

QLineEdit *createCodeEdit(const QString &text, const QString &placeholder, int minWidth = 180)
{
	auto *edit = new QLineEdit(text);
	edit->setPlaceholderText(placeholder);
	edit->setMinimumWidth(minWidth);
	edit->setStyleSheet(QStringLiteral(
		"QLineEdit { background: #1c1f24; color: #e2e8f0; border: 1px solid #3c424d; "
		"border-radius: 3px; padding: 2px 5px; font-family: Consolas, monospace; font-size: 11px; }"));
	return edit;
}

} // namespace

// ---- MethodEntryNodeModel ----

QString MethodEntryNodeModel::caption() const
{
	return QStringLiteral("Event: %1(%2)").arg(m_methodName, m_paramsText);
}

unsigned int MethodEntryNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType MethodEntryNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return ExecData().type();
}

QString MethodEntryNodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Exec");
}

std::shared_ptr<QtNodes::NodeData> MethodEntryNodeModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<ExecData>();
}

QWidget *MethodEntryNodeModel::embeddedWidget()
{
	if (!m_edit)
	{
		m_edit = createCodeEdit(m_methodName, QStringLiteral("Method name"), 150);
		connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_methodName = t;
			Q_EMIT requestNodeUpdate();
		});
	}
	return m_edit;
}

QJsonObject MethodEntryNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("method_name")] = m_methodName;
	json[QStringLiteral("params")] = m_paramsText;
	return json;
}

void MethodEntryNodeModel::load(QJsonObject const &p)
{
	setSignature(p[QStringLiteral("method_name")].toString(QStringLiteral("Update")),
		p[QStringLiteral("params")].toString());
}

void MethodEntryNodeModel::setSignature(const QString &methodName, const QString &paramsText)
{
	m_methodName = methodName;
	m_paramsText = paramsText;
	if (m_edit)
	{
		const bool prev = m_edit->blockSignals(true);
		m_edit->setText(m_methodName);
		m_edit->blockSignals(prev);
	}
	Q_EMIT requestNodeUpdate();
}

// ---- IfBranchNodeModel ----

unsigned int IfBranchNodeModel::nPorts(QtNodes::PortType portType) const
{
	return 2; // In: [Exec, Cond(Bool)], Out: [True(Exec), False(Exec)]
}

QtNodes::NodeDataType IfBranchNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In && portIndex == 1)
		return BoolData().type();
	return ExecData().type();
}

QString IfBranchNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
		return portIndex == 0 ? QStringLiteral("Exec") : QStringLiteral("Cond");
	return portIndex == 0 ? QStringLiteral("True") : QStringLiteral("False");
}

std::shared_ptr<QtNodes::NodeData> IfBranchNodeModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<ExecData>();
}

void IfBranchNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	if (portIndex == 1)
		m_boolIn = std::dynamic_pointer_cast<BoolData>(data);
}

QWidget *IfBranchNodeModel::embeddedWidget()
{
	if (!m_edit)
	{
		m_edit = createCodeEdit(m_conditionText, QStringLiteral("if (condition)"), 190);
		connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_conditionText = t;
		});
	}
	return m_edit;
}

QJsonObject IfBranchNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("condition")] = m_conditionText;
	return json;
}

void IfBranchNodeModel::load(QJsonObject const &p)
{
	setConditionText(p[QStringLiteral("condition")].toString(QStringLiteral("condition")));
}

void IfBranchNodeModel::setConditionText(const QString &cond)
{
	m_conditionText = cond;
	if (m_edit)
	{
		const bool prev = m_edit->blockSignals(true);
		m_edit->setText(m_conditionText);
		m_edit->blockSignals(prev);
	}
}

// ---- LoopNodeModel ----

QString LoopNodeModel::caption() const
{
	return QStringLiteral("Loop (%1)").arg(m_kind);
}

unsigned int LoopNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 2; // In: Exec; Out: Body, Completed
}

QtNodes::NodeDataType LoopNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return ExecData().type();
}

QString LoopNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
		return QStringLiteral("Exec");
	return portIndex == 0 ? QStringLiteral("Body") : QStringLiteral("Done");
}

std::shared_ptr<QtNodes::NodeData> LoopNodeModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<ExecData>();
}

QWidget *LoopNodeModel::embeddedWidget()
{
	if (!m_edit)
	{
		m_edit = createCodeEdit(m_header, QStringLiteral("loop condition"), 200);
		connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_header = t;
		});
	}
	return m_edit;
}

QJsonObject LoopNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("kind")] = m_kind;
	json[QStringLiteral("header")] = m_header;
	return json;
}

void LoopNodeModel::load(QJsonObject const &p)
{
	setLoop(p[QStringLiteral("kind")].toString(QStringLiteral("for")),
		p[QStringLiteral("header")].toString());
}

void LoopNodeModel::setLoop(const QString &kind, const QString &header)
{
	m_kind = kind;
	m_header = header;
	if (m_edit)
	{
		const bool prev = m_edit->blockSignals(true);
		m_edit->setText(m_header);
		m_edit->blockSignals(prev);
	}
	Q_EMIT requestNodeUpdate();
}

// ---- StatementNodeModel ----

QString StatementNodeModel::caption() const
{
	return m_title.isEmpty() ? QStringLiteral("C# Statement") : m_title;
}

unsigned int StatementNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 2 : 1; // In: Exec, Var(String); Out: Exec
}

QtNodes::NodeDataType StatementNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In && portIndex == 1)
		return StringData().type();
	return ExecData().type();
}

QString StatementNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
		return portIndex == 0 ? QStringLiteral("Exec") : QStringLiteral("Ref");
	return QStringLiteral("Exec");
}

std::shared_ptr<QtNodes::NodeData> StatementNodeModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<ExecData>();
}

QWidget *StatementNodeModel::embeddedWidget()
{
	if (!m_edit)
	{
		m_edit = createCodeEdit(m_code, QStringLiteral("C# statement..."), 220);
		m_edit->setToolTip(m_code);
		connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_code = t;
			m_edit->setToolTip(m_code);
		});
	}
	return m_edit;
}

QJsonObject StatementNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("title")] = m_title;
	json[QStringLiteral("code")] = m_code;
	return json;
}

void StatementNodeModel::load(QJsonObject const &p)
{
	setStatement(p[QStringLiteral("title")].toString(QStringLiteral("Statement")),
		p[QStringLiteral("code")].toString());
}

void StatementNodeModel::setStatement(const QString &title, const QString &code)
{
	m_title = title;
	m_code = code;
	if (m_edit)
	{
		const bool prev = m_edit->blockSignals(true);
		m_edit->setText(m_code);
		m_edit->setToolTip(m_code);
		m_edit->blockSignals(prev);
	}
	Q_EMIT requestNodeUpdate();
}

// ---- ReturnNodeModel ----

unsigned int ReturnNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 0;
}

QtNodes::NodeDataType ReturnNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return ExecData().type();
}

QString ReturnNodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Exec");
}

QWidget *ReturnNodeModel::embeddedWidget()
{
	if (!m_edit)
	{
		m_edit = createCodeEdit(m_expr, QStringLiteral("return value (optional)"), 140);
		connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_expr = t;
		});
	}
	return m_edit;
}

QJsonObject ReturnNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("expr")] = m_expr;
	return json;
}

void ReturnNodeModel::load(QJsonObject const &p)
{
	setReturnExpression(p[QStringLiteral("expr")].toString());
}

void ReturnNodeModel::setReturnExpression(const QString &expr)
{
	m_expr = expr;
	if (m_edit)
	{
		const bool prev = m_edit->blockSignals(true);
		m_edit->setText(m_expr);
		m_edit->blockSignals(prev);
	}
}

// ---- ScriptVariableNodeModel ----

QString ScriptVariableNodeModel::caption() const
{
	return QStringLiteral("Var: %1 (%2)").arg(m_varName, m_csType);
}

unsigned int ScriptVariableNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 1 : 0;
}

QtNodes::NodeDataType ScriptVariableNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return StringData().type();
}

QString ScriptVariableNodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return m_varName;
}

std::shared_ptr<QtNodes::NodeData> ScriptVariableNodeModel::outData(QtNodes::PortIndex)
{
	return std::make_shared<StringData>(m_varName);
}

QWidget *ScriptVariableNodeModel::embeddedWidget()
{
	if (!m_edit)
	{
		m_edit = createCodeEdit(m_initialValue, QStringLiteral("default value"), 130);
		connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
			m_initialValue = t;
			Q_EMIT dataUpdated(0);
		});
	}
	return m_edit;
}

QJsonObject ScriptVariableNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("var_name")] = m_varName;
	json[QStringLiteral("cs_type")] = m_csType;
	json[QStringLiteral("initial_value")] = m_initialValue;
	json[QStringLiteral("show_in_editor")] = m_showInEditor;
	return json;
}

void ScriptVariableNodeModel::load(QJsonObject const &p)
{
	setVariable(
		p[QStringLiteral("var_name")].toString(QStringLiteral("value")),
		p[QStringLiteral("cs_type")].toString(QStringLiteral("float")),
		p[QStringLiteral("initial_value")].toString(),
		p[QStringLiteral("show_in_editor")].toBool(true));
}

void ScriptVariableNodeModel::setVariable(
	const QString &varName,
	const QString &csType,
	const QString &initialValue,
	bool showInEditor)
{
	m_varName = varName;
	m_csType = csType;
	m_initialValue = initialValue;
	m_showInEditor = showInEditor;
	if (m_edit)
	{
		const bool prev = m_edit->blockSignals(true);
		m_edit->setText(m_initialValue);
		m_edit->blockSignals(prev);
	}
	Q_EMIT dataUpdated(0);
	Q_EMIT requestNodeUpdate();
}

} // namespace LogicGraph
