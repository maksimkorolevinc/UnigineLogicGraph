#include "CompileOutputPanel.h"

#include <QLabel>
#include <QVBoxLayout>

namespace LogicGraph::Editor
{

namespace
{
constexpr int kRoleNodeId = Qt::UserRole + 1;
constexpr int kRoleGraphId = Qt::UserRole + 2;
} // namespace

CompileOutputPanel::CompileOutputPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 2, 4, 2);
	layout->setSpacing(2);

	m_list = new QListWidget(this);
	m_list->setMinimumHeight(48);
	layout->addWidget(m_list);

	connect(m_list, &QListWidget::itemDoubleClicked, this, &CompileOutputPanel::onItemActivated);
}

void CompileOutputPanel::setCompileResult(const Codegen::CompileResult &result, const QString &writtenPath)
{
	m_list->clear();

	if (result.ok)
	{
		const QString msg = writtenPath.isEmpty()
			? QStringLiteral("[OK] Compiled %1").arg(result.fileName)
			: QStringLiteral("[OK] Compiled %1 -> %2").arg(result.fileName, writtenPath);
		auto *item = new QListWidgetItem(msg, m_list);
		item->setForeground(QColor(147, 215, 59));
	}
	else
	{
		auto *hdr = new QListWidgetItem(
			QStringLiteral("[FAILED] %1 could not compile (%2 issue(s))")
				.arg(result.fileName)
				.arg(result.diagnostics.size()),
			m_list);
		hdr->setForeground(QColor(255, 108, 108));
	}

	for (const Codegen::CompileDiagnostic &d : result.diagnostics)
	{
		QString prefix;
		QColor color(194, 197, 204);
		if (d.severity == Codegen::DiagnosticSeverity::Error)
		{
			prefix = QStringLiteral("[Error]");
			color = QColor(255, 108, 108);
		}
		else if (d.severity == Codegen::DiagnosticSeverity::Warning)
		{
			prefix = QStringLiteral("[Warning]");
			color = QColor(235, 186, 68);
		}
		else
		{
			prefix = QStringLiteral("[Info]");
		}

		QString line = prefix;
		if (d.nodeId != 0)
			line += QStringLiteral(" [Node #%1]").arg(d.nodeId);
		line += QLatin1Char(' ') + d.message;

		auto *item = new QListWidgetItem(line, m_list);
		item->setForeground(color);
		if (d.nodeId != 0)
			item->setData(kRoleNodeId, static_cast<qulonglong>(d.nodeId));
		if (!d.graphId.isEmpty())
			item->setData(kRoleGraphId, d.graphId);
	}
}

void CompileOutputPanel::appendStatusMessage(const QString &message, bool isError)
{
	auto *item = new QListWidgetItem(message, m_list);
	item->setForeground(isError ? QColor(255, 108, 108) : QColor(136, 192, 216));
	m_list->scrollToBottom();
}

void CompileOutputPanel::clear()
{
	m_list->clear();
}

void CompileOutputPanel::onItemActivated(QListWidgetItem *item)
{
	if (!item)
		return;
	const qulonglong id = item->data(kRoleNodeId).toULongLong();
	const QString graphId = item->data(kRoleGraphId).toString();
	if (id != 0 || !graphId.isEmpty())
		Q_EMIT diagnosticActivated(graphId, static_cast<QtNodes::NodeId>(id));
}

} // namespace LogicGraph::Editor
