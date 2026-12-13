#pragma once

#include "../codegen/ICodegenBackend.h"

#include <QtNodes/Definitions>

#include <QListWidget>
#include <QString>
#include <QWidget>

#include <vector>

namespace LogicGraph::Editor
{

class CompileOutputPanel final : public QWidget
{
	Q_OBJECT

public:
	explicit CompileOutputPanel(QWidget *parent = nullptr);

	void setCompileResult(
		const Codegen::CompileResult &result,
		const QString &writtenPath = {});
	void appendStatusMessage(const QString &message, bool isError = false);
	void clear();
	int errorCount() const { return m_errorCount; }

Q_SIGNALS:
	void diagnosticActivated(const QString &graphId, QtNodes::NodeId nodeId);
	void closeRequested();

private Q_SLOTS:
	void onItemActivated(QListWidgetItem *item);

private:
	QListWidget *m_list = nullptr;
	int m_errorCount = 0;
};

} // namespace LogicGraph::Editor
