#pragma once

#include "../data/LogicNodeData.h"

#include <QtNodes/NodeDelegateModel>

#include <QLabel>
#include <QString>
#include <QStringList>
#include <QVector>

#include <unordered_map>

namespace LogicGraph
{

struct CSharpPortSpec
{
	QString name;
	QString typeId; // "float", "int", "bool", "string", "vec3"
	QString csTypeName;
};

struct CSharpScriptInfo
{
	QString filePath;
	QString fileName;
	QString className;
	QString baseClass;
	QVector<CSharpPortSpec> inputParams;
	int totalParamCount = 0;
	QStringList methods;
	bool valid = false;
	QString error;
};

CSharpScriptInfo parseCSharpScriptFile(const QString &filePath, int maxInputPorts = 12);

class CSharpScriptNodeModel final : public QtNodes::NodeDelegateModel
{
	Q_OBJECT

public:
	CSharpScriptNodeModel();
	~CSharpScriptNodeModel() override = default;

	static QString Name() { return QStringLiteral("C# Script"); }
	QString name() const override { return Name(); }
	QString caption() const override;

	unsigned int nPorts(QtNodes::PortType portType) const override;
	QtNodes::NodeDataType dataType(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	QString portCaption(QtNodes::PortType portType, QtNodes::PortIndex portIndex) const override;
	bool portCaptionVisible(QtNodes::PortType, QtNodes::PortIndex) const override { return true; }

	std::shared_ptr<QtNodes::NodeData> outData(QtNodes::PortIndex port) override;
	void setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex portIndex) override;
	QWidget *embeddedWidget() override;

	QJsonObject save() const override;
	void load(QJsonObject const &p) override;

	void setScriptPath(const QString &filePath);
	const QString &scriptPath() const { return m_scriptPath; }
	const CSharpScriptInfo &scriptInfo() const { return m_info; }

public Q_SLOTS:
	void reloadScript();
	void browseScriptFile();
	void openInExternalEditor();
	void logScriptState();

private:
	void applyParsedInfo(const CSharpScriptInfo &newInfo);
	void updateEmbeddedUi();
	static QtNodes::NodeDataType dataTypeForId(const QString &typeId);

private:
	QString m_scriptPath;
	CSharpScriptInfo m_info;
	std::unordered_map<QtNodes::PortIndex, std::weak_ptr<QtNodes::NodeData>> m_inputs;

	std::shared_ptr<StringData> m_outPath;
	std::shared_ptr<StringData> m_outClassName;

	QWidget *m_container = nullptr;
	QLabel *m_titleLabel = nullptr;
	QLabel *m_detailsLabel = nullptr;
};

} // namespace LogicGraph
