#include "CompileOutputPanel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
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
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *headerBar = new QWidget(this);
	headerBar->setFixedHeight(22);
	auto *hdrLayout = new QHBoxLayout(headerBar);
	hdrLayout->setContentsMargins(6, 0, 4, 0);
	hdrLayout->setSpacing(4);

	auto *hdrTitle = new QLabel(QStringLiteral("Output Log"), headerBar);
	hdrTitle->setProperty("lgRole", QStringLiteral("panelHeader"));

	auto *clearBtn = new QToolButton(headerBar);
	clearBtn->setText(QStringLiteral("Clear"));
	clearBtn->setAutoRaise(true);
	clearBtn->setProperty("lgCompact", true);
	clearBtn->setFixedHeight(18);
	connect(clearBtn, &QToolButton::clicked, this, &CompileOutputPanel::clear);

	auto *closeBtn = new QToolButton(headerBar);
	closeBtn->setText(QStringLiteral("x"));
	closeBtn->setToolTip(QStringLiteral("Hide Output Log"));
	closeBtn->setAutoRaise(true);
	closeBtn->setProperty("lgIconBtn", true);
	closeBtn->setFixedSize(18, 18);
	connect(closeBtn, &QToolButton::clicked, this, &CompileOutputPanel::closeRequested);

	hdrLayout->addWidget(hdrTitle);
	hdrLayout->addStretch(1);
	hdrLayout->addWidget(clearBtn);
	hdrLayout->addWidget(closeBtn);

	m_list = new QListWidget(this);
	m_list->setMinimumHeight(48);
	layout->addWidget(headerBar);
	layout->addWidget(m_list, 1);

	connect(m_list, &QListWidget::itemDoubleClicked, this, &CompileOutputPanel::onItemActivated);
}

void CompileOutputPanel::setCompileResult(const Codegen::CompileResult &result, const QString &writtenPath)
{
	m_list->clear();
	m_errorCount = 0;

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
			++m_errorCount;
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
	m_errorCount = 0;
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
