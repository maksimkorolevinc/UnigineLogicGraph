#include "CSharpScriptNode.h"

#include <UnigineLog.h>

#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QUrl>
#include <QVBoxLayout>

namespace LogicGraph
{

namespace
{

QString mapCSharpTypeToPinId(const QString &rawType)
{
	QString t = rawType.trimmed();
	const int lastDot = t.lastIndexOf(QLatin1Char('.'));
	if (lastDot >= 0)
		t = t.mid(lastDot + 1);

	const QString lower = t.toLower();
	if (lower == QStringLiteral("float") || lower == QStringLiteral("double") ||
		lower == QStringLiteral("single") || lower == QStringLiteral("scalar"))
	{
		return QStringLiteral("float");
	}
	if (lower == QStringLiteral("int") || lower == QStringLiteral("int32") ||
		lower == QStringLiteral("uint") || lower == QStringLiteral("long"))
	{
		return QStringLiteral("int");
	}
	if (lower == QStringLiteral("bool") || lower == QStringLiteral("boolean"))
	{
		return QStringLiteral("bool");
	}
	if (lower == QStringLiteral("string"))
	{
		return QStringLiteral("string");
	}
	if (lower == QStringLiteral("vec3") || lower == QStringLiteral("dvec3"))
	{
		return QStringLiteral("vec3");
	}
	return {};
}

QString stripCSharpComments(const QString &source)
{
	QString out = source;
	// Remove block comments /* ... */
	static const QRegularExpression blockComment(QStringLiteral(R"(/\*[\s\S]*?\*/)"));
	out.replace(blockComment, QStringLiteral(" "));
	// Remove single-line comments // ...
	static const QRegularExpression lineComment(QStringLiteral(R"(//[^\r\n]*)"));
	out.replace(lineComment, QString());
	return out;
}

} // namespace

CSharpScriptInfo parseCSharpScriptFile(const QString &filePath, int maxInputPorts)
{
	CSharpScriptInfo info;
	info.filePath = QFileInfo(filePath).absoluteFilePath();
	info.fileName = QFileInfo(filePath).fileName();

	QFile file(info.filePath);
	if (!file.exists())
	{
		info.error = QStringLiteral("File not found");
		return info;
	}
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		info.error = QStringLiteral("Cannot open file");
		return info;
	}

	QTextStream stream(&file);
	const QString rawSource = stream.readAll();
	const QString code = stripCSharpComments(rawSource);

	// 1. Find primary class declaration
	static const QRegularExpression classRe(
		QStringLiteral(R"(\b(?:public|internal|private|protected)?\s*(?:static|abstract|sealed)?\s*(?:partial\s+)?class\s+([A-Za-z_][A-Za-z0-9_]*)(?:\s*:\s*([A-Za-z0-9_.<>]+))?)"));
	const QRegularExpressionMatch classMatch = classRe.match(code);
	if (classMatch.hasMatch())
	{
		info.className = classMatch.captured(1);
		info.baseClass = classMatch.captured(2);
	}
	else
	{
		info.className = QFileInfo(filePath).completeBaseName();
	}

	// 2. Find [ShowInEditor] fields (private/protected/public) and public fields
	QSet<QString> seenNames;
	auto tryAddField = [&](const QString &typeStr, const QString &fieldName) {
		if (seenNames.contains(fieldName))
			return;
		const QString pinId = mapCSharpTypeToPinId(typeStr);
		if (pinId.isEmpty())
			return;

		seenNames.insert(fieldName);
		info.totalParamCount++;
		if (info.inputParams.size() < maxInputPorts)
		{
			info.inputParams.push_back(CSharpPortSpec{fieldName, pinId, typeStr.trimmed()});
		}
	};

	// Match [ShowInEditor] followed by optional other [Attributes(...)] then field declaration
	static const QRegularExpression showInEditorRe(
		QStringLiteral(R"(\[\s*ShowInEditor(?:\s*\([^\]]*\))?\s*\](?:\s*\[[^\]]*\])*\s*(?:public|private|protected|internal)?\s*(?:readonly\s+)?([A-Za-z_][A-Za-z0-9_.]*)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:=|;))"));
	auto itEditor = showInEditorRe.globalMatch(code);
	while (itEditor.hasNext())
	{
		const QRegularExpressionMatch m = itEditor.next();
		tryAddField(m.captured(1), m.captured(2));
	}

	// Also match plain public fields/auto-properties of supported types
	static const QRegularExpression publicFieldRe(
		QStringLiteral(R"(\bpublic\s+(?:readonly\s+)?([A-Za-z_][A-Za-z0-9_.]*)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:=|;|\{\s*get\b))"));
	auto itPub = publicFieldRe.globalMatch(code);
	while (itPub.hasNext())
	{
		const QRegularExpressionMatch m = itPub.next();
		const QString typeToken = m.captured(1);
		if (typeToken == QStringLiteral("class") || typeToken == QStringLiteral("struct") ||
			typeToken == QStringLiteral("enum") || typeToken == QStringLiteral("void"))
		{
			continue;
		}
		tryAddField(typeToken, m.captured(2));
	}

	// 3. Find notable methods (UNIGINE Component lifecycle + public methods)
	static const QRegularExpression methodRe(
		QStringLiteral(R"(\b(?:public|private|protected)\s+(?:virtual\s+|override\s+|static\s+|async\s+)*([A-Za-z_][A-Za-z0-9_.<>]*)\s+([A-Za-z_][A-Za-z0-9_]*)\s*\([^;{}]*\)\s*\{)"));
	QSet<QString> seenMethods;
	auto itMethod = methodRe.globalMatch(code);
	while (itMethod.hasNext() && info.methods.size() < 8)
	{
		const QRegularExpressionMatch m = itMethod.next();
		const QString methodName = m.captured(2);
		if (methodName == info.className || seenMethods.contains(methodName))
			continue;
		if (methodName == QStringLiteral("Init") || methodName == QStringLiteral("Update") ||
			methodName == QStringLiteral("UpdatePhysics") || methodName == QStringLiteral("Shutdown") ||
			m.captured(0).startsWith(QStringLiteral("public")))
		{
			seenMethods.insert(methodName);
			info.methods.push_back(methodName + QStringLiteral("()"));
		}
	}

	info.valid = true;
	return info;
}

// ---- CSharpScriptNodeModel ----

CSharpScriptNodeModel::CSharpScriptNodeModel()
{
	m_outPath = std::make_shared<StringData>(QString());
	m_outClassName = std::make_shared<StringData>(QString());
}

QString CSharpScriptNodeModel::caption() const
{
	if (!m_info.className.isEmpty())
		return QStringLiteral("C#: %1").arg(m_info.className);
	if (!m_info.fileName.isEmpty())
		return QStringLiteral("C#: %1").arg(m_info.fileName);
	return QStringLiteral("C# Script");
}

unsigned int CSharpScriptNodeModel::nPorts(QtNodes::PortType portType) const
{
	if (portType == QtNodes::PortType::In)
		return static_cast<unsigned int>(m_info.inputParams.size());
	return 2; // Out 0: Class Name (String), Out 1: File Path (String)
}

QtNodes::NodeDataType CSharpScriptNodeModel::dataTypeForId(const QString &typeId)
{
	if (typeId == QStringLiteral("float"))
		return FloatData().type();
	if (typeId == QStringLiteral("int"))
		return IntData().type();
	if (typeId == QStringLiteral("bool"))
		return BoolData().type();
	if (typeId == QStringLiteral("vec3"))
		return Vec3Data().type();
	return StringData().type();
}

QtNodes::NodeDataType CSharpScriptNodeModel::dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
	{
		if (static_cast<int>(portIndex) < m_info.inputParams.size())
			return dataTypeForId(m_info.inputParams[static_cast<int>(portIndex)].typeId);
		return StringData().type();
	}
	return StringData().type();
}

QString CSharpScriptNodeModel::portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const
{
	if (portType == QtNodes::PortType::In)
	{
		if (static_cast<int>(portIndex) < m_info.inputParams.size())
			return m_info.inputParams[static_cast<int>(portIndex)].name;
		return {};
	}
	return portIndex == 0 ? QStringLiteral("Class") : QStringLiteral("Path");
}

std::shared_ptr<QtNodes::NodeData> CSharpScriptNodeModel::outData(QtNodes::PortIndex port)
{
	if (port == 0)
		return m_outClassName;
	if (port == 1)
		return m_outPath;
	return nullptr;
}

void CSharpScriptNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex)
{
	if (data)
		m_inputs[portIndex] = data;
	else
		m_inputs.erase(portIndex);
}

QWidget *CSharpScriptNodeModel::embeddedWidget()
{
	if (!m_container)
	{
		m_container = new QWidget();
		auto *layout = new QVBoxLayout(m_container);
		layout->setContentsMargins(4, 4, 4, 4);
		layout->setSpacing(4);

		m_titleLabel = new QLabel(m_container);
		m_titleLabel->setStyleSheet(QStringLiteral(
			"QLabel { color: #8ad4ff; font-weight: bold; font-size: 11px; }"));
		m_titleLabel->setMinimumWidth(175);

		m_detailsLabel = new QLabel(m_container);
		m_detailsLabel->setWordWrap(true);
		m_detailsLabel->setStyleSheet(QStringLiteral(
			"QLabel { background: #1c1f24; color: #c5ccd8; border: 1px solid #353b46; "
			"border-radius: 3px; padding: 4px; font-size: 10px; font-family: Consolas, monospace; }"));

		auto *btnRow = new QHBoxLayout();
		btnRow->setContentsMargins(0, 0, 0, 0);
		btnRow->setSpacing(4);

		auto *browseBtn = new QPushButton(QStringLiteral("Browse..."), m_container);
		auto *reloadBtn = new QPushButton(QStringLiteral("Reload"), m_container);
		auto *openBtn = new QPushButton(QStringLiteral("Open"), m_container);
		auto *logBtn = new QPushButton(QStringLiteral("Log"), m_container);

		browseBtn->setFixedHeight(22);
		reloadBtn->setFixedHeight(22);
		openBtn->setFixedHeight(22);
		logBtn->setFixedHeight(22);

		connect(browseBtn, &QPushButton::clicked, this, &CSharpScriptNodeModel::browseScriptFile);
		connect(reloadBtn, &QPushButton::clicked, this, &CSharpScriptNodeModel::reloadScript);
		connect(openBtn, &QPushButton::clicked, this, &CSharpScriptNodeModel::openInExternalEditor);
		connect(logBtn, &QPushButton::clicked, this, &CSharpScriptNodeModel::logScriptState);

		btnRow->addWidget(browseBtn);
		btnRow->addWidget(reloadBtn);
		btnRow->addWidget(openBtn);
		btnRow->addWidget(logBtn);

		layout->addWidget(m_titleLabel);
		layout->addWidget(m_detailsLabel);
		layout->addLayout(btnRow);

		updateEmbeddedUi();
	}
	return m_container;
}

QJsonObject CSharpScriptNodeModel::save() const
{
	QJsonObject json = NodeDelegateModel::save();
	json[QStringLiteral("script_path")] = m_scriptPath;
	return json;
}

void CSharpScriptNodeModel::load(QJsonObject const &p)
{
	const QString path = p[QStringLiteral("script_path")].toString();
	if (!path.isEmpty())
	{
		setScriptPath(path);
	}
}

void CSharpScriptNodeModel::setScriptPath(const QString &filePath)
{
	m_scriptPath = QFileInfo(filePath).absoluteFilePath();
	const CSharpScriptInfo parsed = parseCSharpScriptFile(m_scriptPath);
	applyParsedInfo(parsed);
}

void CSharpScriptNodeModel::reloadScript()
{
	if (m_scriptPath.isEmpty())
		return;
	applyParsedInfo(parseCSharpScriptFile(m_scriptPath));
}

void CSharpScriptNodeModel::browseScriptFile()
{
	const QString startDir = m_scriptPath.isEmpty()
		? QString()
		: QFileInfo(m_scriptPath).absolutePath();
	const QString chosen = QFileDialog::getOpenFileName(
		nullptr,
		QStringLiteral("Select C# Script"),
		startDir,
		QStringLiteral("C# Scripts (*.cs);;All Files (*.*)"));
	if (!chosen.isEmpty())
	{
		setScriptPath(chosen);
	}
}

void CSharpScriptNodeModel::openInExternalEditor()
{
	if (!m_scriptPath.isEmpty() && QFileInfo::exists(m_scriptPath))
	{
		QDesktopServices::openUrl(QUrl::fromLocalFile(m_scriptPath));
	}
}

void CSharpScriptNodeModel::logScriptState()
{
	QStringList summary;
	summary << QStringLiteral("Class=%1").arg(m_info.className.isEmpty() ? QStringLiteral("<none>") : m_info.className);
	summary << QStringLiteral("File=%1").arg(m_scriptPath.isEmpty() ? QStringLiteral("<none>") : m_scriptPath);

	for (int i = 0; i < m_info.inputParams.size(); ++i)
	{
		const auto it = m_inputs.find(static_cast<QtNodes::PortIndex>(i));
		if (it != m_inputs.end())
		{
			if (auto val = it->second.lock())
			{
				summary << QStringLiteral("%1=%2").arg(m_info.inputParams[i].name, formatAnyNodeData(val));
			}
		}
	}

	const QByteArray utf8 = summary.join(QStringLiteral(" | ")).toUtf8();
	Unigine::Log::message("[LogicGraph][C#] %s\n", utf8.constData());
}

void CSharpScriptNodeModel::applyParsedInfo(const CSharpScriptInfo &newInfo)
{
	const int oldCount = m_info.inputParams.size();
	if (oldCount > 0)
	{
		Q_EMIT portsAboutToBeDeleted(QtNodes::PortType::In, 0, static_cast<QtNodes::PortIndex>(oldCount - 1));
		m_info.inputParams.clear();
		m_inputs.clear();
		Q_EMIT portsDeleted();
	}

	CSharpScriptInfo metadataOnly = newInfo;
	metadataOnly.inputParams.clear();
	m_info = metadataOnly;

	const int newCount = newInfo.inputParams.size();
	if (newCount > 0)
	{
		Q_EMIT portsAboutToBeInserted(QtNodes::PortType::In, 0, static_cast<QtNodes::PortIndex>(newCount - 1));
		m_info.inputParams = newInfo.inputParams;
		Q_EMIT portsInserted();
	}

	m_outClassName = std::make_shared<StringData>(m_info.className);
	m_outPath = std::make_shared<StringData>(m_scriptPath);

	if (!m_info.valid && !m_scriptPath.isEmpty())
	{
		setValidationState({QtNodes::NodeValidationState::State::Error, m_info.error});
	}
	else
	{
		setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	}

	updateEmbeddedUi();

	Q_EMIT dataUpdated(0);
	Q_EMIT dataUpdated(1);
	Q_EMIT embeddedWidgetSizeUpdated();
	Q_EMIT requestNodeUpdate();
}

void CSharpScriptNodeModel::updateEmbeddedUi()
{
	if (!m_titleLabel || !m_detailsLabel)
		return;

	if (m_scriptPath.isEmpty())
	{
		m_titleLabel->setText(QStringLiteral("Drop a .cs file here"));
		m_detailsLabel->setText(QStringLiteral("Drag & drop a C# script from\nUNIGINE Asset Browser or Explorer"));
		return;
	}

	QString title = m_info.fileName;
	if (!m_info.baseClass.isEmpty())
		title += QStringLiteral("  (: %1)").arg(m_info.baseClass);
	m_titleLabel->setText(title);
	m_titleLabel->setToolTip(m_scriptPath);

	QStringList lines;
	if (!m_info.valid)
	{
		lines << QStringLiteral("Error: %1").arg(m_info.error);
	}
	else
	{
		QString paramLine = QStringLiteral("Inputs: %1").arg(m_info.inputParams.size());
		if (m_info.totalParamCount > m_info.inputParams.size())
			paramLine += QStringLiteral(" (+%1 more)").arg(m_info.totalParamCount - m_info.inputParams.size());
		lines << paramLine;

		if (!m_info.methods.isEmpty())
		{
			QStringList shown = m_info.methods.mid(0, 4);
			lines << QStringLiteral("Methods: %1").arg(shown.join(QStringLiteral(", ")));
		}
	}

	m_detailsLabel->setText(lines.join(QLatin1Char('\n')));
	m_detailsLabel->setToolTip(m_scriptPath);
}

} // namespace LogicGraph
