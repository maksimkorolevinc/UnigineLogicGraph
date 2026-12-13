#include "BlueprintSearchPanel.h"
#include "BlueprintGraphModel.h"

#include <QColor>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace LogicGraph::Editor
{

namespace
{

constexpr int kRoleGraphId = Qt::UserRole + 1;
constexpr int kRoleTargetKind = Qt::UserRole + 2;
constexpr int kRoleTargetId = Qt::UserRole + 3;

QColor colorForCategory(const QString &category)
{
	if (category == QStringLiteral("Event"))
		return QColor(184, 76, 76);
	if (category == QStringLiteral("Function"))
		return QColor(71, 128, 157);
	if (category == QStringLiteral("Variable"))
		return QColor(102, 168, 92);
	if (category == QStringLiteral("Comment"))
		return QColor(122, 134, 154);
	if (category == QStringLiteral("Arrays"))
		return QColor(196, 146, 62);
	return QColor(142, 150, 166);
}

QIcon makeDotIcon(const QColor &color)
{
	QPixmap pm(10, 10);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawEllipse(1, 1, 8, 8);
	return QIcon(pm);
}

} // namespace

BlueprintSearchPanel::BlueprintSearchPanel(BlueprintGraphModel *model, QWidget *parent)
	: QWidget(parent)
	, m_model(model)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *headerBar = new QWidget(this);
	headerBar->setFixedHeight(22);
	auto *hdrLayout = new QHBoxLayout(headerBar);
	hdrLayout->setContentsMargins(6, 0, 4, 0);
	hdrLayout->setSpacing(6);

	m_titleLabel = new QLabel(QStringLiteral("Find in Blueprint"), headerBar);
	m_titleLabel->setProperty("lgRole", QStringLiteral("panelHeader"));

	m_countLabel = new QLabel(headerBar);
	m_countLabel->setProperty("lgRole", QStringLiteral("status"));

	m_textSearchBtn = new QToolButton(headerBar);
	m_textSearchBtn->setText(QStringLiteral("Text Search"));
	m_textSearchBtn->setAutoRaise(true);
	m_textSearchBtn->setProperty("lgCompact", true);
	m_textSearchBtn->setFixedHeight(18);
	m_textSearchBtn->setVisible(false);
	connect(m_textSearchBtn, &QToolButton::clicked, this, [this]() {
		showTextSearch(m_queryEdit ? m_queryEdit->text() : QString());
	});

	auto *closeBtn = new QToolButton(headerBar);
	closeBtn->setText(QStringLiteral("x"));
	closeBtn->setToolTip(QStringLiteral("Close Find Panel (Esc)"));
	closeBtn->setAutoRaise(true);
	closeBtn->setProperty("lgIconBtn", true);
	closeBtn->setFixedSize(18, 18);
	connect(closeBtn, &QToolButton::clicked, this, &BlueprintSearchPanel::closeRequested);

	hdrLayout->addWidget(m_titleLabel);
	hdrLayout->addWidget(m_countLabel);
	hdrLayout->addStretch(1);
	hdrLayout->addWidget(m_textSearchBtn);
	hdrLayout->addWidget(closeBtn);

	auto *searchRow = new QWidget(this);
	auto *searchRowLayout = new QHBoxLayout(searchRow);
	searchRowLayout->setContentsMargins(6, 2, 6, 4);
	searchRowLayout->setSpacing(4);

	m_queryEdit = new QLineEdit(searchRow);
	m_queryEdit->setPlaceholderText(QStringLiteral("Search nodes, variables, functions, comments, pin values..."));
	m_queryEdit->setClearButtonEnabled(true);
	m_queryEdit->installEventFilter(this);
	connect(m_queryEdit, &QLineEdit::textChanged, this, &BlueprintSearchPanel::onQueryChanged);
	searchRowLayout->addWidget(m_queryEdit, 1);

	m_list = new QListWidget(this);
	m_list->setMinimumHeight(64);
	m_list->installEventFilter(this);
	connect(m_list, &QListWidget::itemClicked, this, &BlueprintSearchPanel::onItemActivated);
	connect(m_list, &QListWidget::itemActivated, this, &BlueprintSearchPanel::onItemActivated);

	layout->addWidget(headerBar);
	layout->addWidget(searchRow);
	layout->addWidget(m_list, 1);

	if (m_model)
	{
		connect(m_model, &QtNodes::AbstractGraphModel::modelReset, this, &BlueprintSearchPanel::scheduleRefresh);
		connect(m_model, &QtNodes::AbstractGraphModel::nodeCreated, this, &BlueprintSearchPanel::scheduleRefresh);
		connect(m_model, &QtNodes::AbstractGraphModel::nodeDeleted, this, &BlueprintSearchPanel::scheduleRefresh);
		connect(m_model, &BlueprintGraphModel::variablesChanged, this, &BlueprintSearchPanel::scheduleRefresh);
		connect(m_model, &BlueprintGraphModel::eventDispatchersChanged, this, &BlueprintSearchPanel::scheduleRefresh);
		connect(m_model, &BlueprintGraphModel::graphsChanged, this, &BlueprintSearchPanel::scheduleRefresh);
		connect(m_model, &BlueprintGraphModel::commentsChanged, this, &BlueprintSearchPanel::scheduleRefresh);
	}

	refreshResults();
}

void BlueprintSearchPanel::showTextSearch(const QString &query)
{
	m_mode = SearchMode::Text;
	m_symbolId.clear();
	if (m_queryEdit && !query.isEmpty())
	{
		m_updatingQuery = true;
		m_queryEdit->setText(query);
		m_updatingQuery = false;
	}
	focusSearchInput();
	refreshResults();
}

void BlueprintSearchPanel::showVariableReferences(const QString &variableId)
{
	m_mode = SearchMode::VariableRefs;
	m_symbolId = variableId;
	refreshResults();
}

void BlueprintSearchPanel::showFunctionReferences(const QString &graphId)
{
	m_mode = SearchMode::FunctionRefs;
	m_symbolId = graphId;
	refreshResults();
}

void BlueprintSearchPanel::showEventDispatcherReferences(const QString &dispatcherId)
{
	m_mode = SearchMode::EventDispatcherRefs;
	m_symbolId = dispatcherId;
	refreshResults();
}

void BlueprintSearchPanel::focusSearchInput()
{
	if (!m_queryEdit)
		return;
	m_queryEdit->setFocus();
	m_queryEdit->selectAll();
}

void BlueprintSearchPanel::detachModel()
{
	if (m_model)
	{
		disconnect(m_model, nullptr, this, nullptr);
		m_model = nullptr;
	}
}

bool BlueprintSearchPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (event && event->type() == QEvent::KeyPress)
	{
		auto *ke = static_cast<QKeyEvent *>(event);
		if (ke->key() == Qt::Key_Escape)
		{
			Q_EMIT closeRequested();
			return true;
		}
		if (watched == m_queryEdit)
		{
			if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
			{
				QListWidgetItem *target = m_list ? m_list->currentItem() : nullptr;
				if (!target || target->data(kRoleTargetId).toULongLong() == 0)
				{
					if (m_list)
					{
						for (int i = 0; i < m_list->count(); ++i)
						{
							if (m_list->item(i)->data(kRoleTargetId).toULongLong() != 0)
							{
								target = m_list->item(i);
								m_list->setCurrentItem(target);
								break;
							}
						}
					}
				}
				activateItem(target);
				return true;
			}
			if (ke->key() == Qt::Key_Down && m_list && m_list->count() > 0)
			{
				m_list->setFocus();
				if (!m_list->currentItem())
					m_list->setCurrentRow(0);
				return true;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

void BlueprintSearchPanel::onQueryChanged(const QString &)
{
	if (m_updatingQuery)
		return;
	m_mode = SearchMode::Text;
	m_symbolId.clear();
	refreshResults();
}

void BlueprintSearchPanel::onItemActivated(QListWidgetItem *item)
{
	activateItem(item);
}

void BlueprintSearchPanel::activateItem(QListWidgetItem *item)
{
	if (!item)
		return;
	const quint64 targetId = item->data(kRoleTargetId).toULongLong();
	if (targetId == 0)
		return;
	const QString graphId = item->data(kRoleGraphId).toString();
	const auto kind = static_cast<Core::SearchTargetKind>(item->data(kRoleTargetKind).toInt());
	Q_EMIT matchActivated(graphId, kind, targetId);
}

void BlueprintSearchPanel::scheduleRefresh()
{
	if (m_refreshQueued || !isVisible())
		return;
	m_refreshQueued = true;
	QTimer::singleShot(0, this, [this]() {
		m_refreshQueued = false;
		if (m_model)
			refreshResults();
	});
}

void BlueprintSearchPanel::updateHeaderText(int matchCount)
{
	QString title = QStringLiteral("Find in Blueprint");
	if (m_model && m_mode != SearchMode::Text)
	{
		QString symName = m_symbolId;
		if (m_mode == SearchMode::VariableRefs)
		{
			if (const Core::VariableDecl *v = m_model->document().findVariable(m_symbolId))
				symName = v->name;
		}
		else if (m_mode == SearchMode::FunctionRefs)
		{
			if (const Core::FunctionGraph *fg = m_model->document().findGraph(m_symbolId))
				symName = fg->name;
		}
		else if (m_mode == SearchMode::EventDispatcherRefs)
		{
			if (const Core::EventDispatcherDecl *d = m_model->document().findEventDispatcher(m_symbolId))
				symName = d->name;
		}
		title = QStringLiteral("References: %1").arg(symName);
	}

	if (m_titleLabel)
		m_titleLabel->setText(title);
	if (m_textSearchBtn)
		m_textSearchBtn->setVisible(m_mode != SearchMode::Text);
	if (m_countLabel)
	{
		if (m_mode == SearchMode::Text && m_queryEdit && m_queryEdit->text().trimmed().isEmpty())
			m_countLabel->clear();
		else
			m_countLabel->setText(QStringLiteral("(%1)").arg(matchCount));
	}
}

void BlueprintSearchPanel::refreshResults()
{
	if (!m_list)
		return;

	m_list->clear();
	if (!m_model)
	{
		updateHeaderText(0);
		return;
	}

	std::vector<Core::SearchMatch> matches;
	if (m_mode == SearchMode::VariableRefs)
		matches = Core::findVariableReferences(m_model->document(), m_model->types(), m_model->catalog(), m_symbolId);
	else if (m_mode == SearchMode::FunctionRefs)
		matches = Core::findFunctionReferences(m_model->document(), m_model->types(), m_model->catalog(), m_symbolId);
	else if (m_mode == SearchMode::EventDispatcherRefs)
		matches = Core::findEventDispatcherReferences(m_model->document(), m_model->types(), m_model->catalog(), m_symbolId);
	else
		matches = Core::searchBlueprint(
			m_model->document(),
			m_model->types(),
			m_model->catalog(),
			m_queryEdit ? m_queryEdit->text() : QString());

	updateHeaderText(static_cast<int>(matches.size()));

	if (matches.empty())
	{
		const QString msg = (m_mode == SearchMode::Text && m_queryEdit && m_queryEdit->text().trimmed().isEmpty())
			? QStringLiteral("Type to search across all graphs...")
			: QStringLiteral("No matches found.");
		auto *emptyItem = new QListWidgetItem(msg, m_list);
		emptyItem->setFlags(Qt::NoItemFlags);
		emptyItem->setForeground(QColor(138, 144, 156));
		return;
	}

	for (const Core::SearchMatch &m : matches)
	{
		QString text = QStringLiteral("[%1]  %2").arg(m.graphName, m.title);
		if (!m.detail.isEmpty())
			text += QStringLiteral("  —  %1").arg(m.detail);

		auto *item = new QListWidgetItem(makeDotIcon(colorForCategory(m.category)), text, m_list);
		item->setData(kRoleGraphId, m.graphId);
		item->setData(kRoleTargetKind, static_cast<int>(m.targetKind));
		item->setData(kRoleTargetId, static_cast<qulonglong>(m.targetId));
		item->setToolTip(QStringLiteral("%1 (%2)\nClick to focus in graph").arg(m.title, m.graphName));
	}
}

} // namespace LogicGraph::Editor
