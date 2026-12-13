#pragma once

#include "../core/BlueprintSearch.h"

#include <QString>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QToolButton;

namespace LogicGraph::Editor
{

class BlueprintGraphModel;

class BlueprintSearchPanel final : public QWidget
{
	Q_OBJECT

public:
	explicit BlueprintSearchPanel(BlueprintGraphModel *model, QWidget *parent = nullptr);

	void showTextSearch(const QString &query = {});
	void showVariableReferences(const QString &variableId);
	void showFunctionReferences(const QString &graphId);
	void showEventDispatcherReferences(const QString &dispatcherId);
	void focusSearchInput();
	void detachModel();

Q_SIGNALS:
	void matchActivated(const QString &graphId, LogicGraph::Core::SearchTargetKind kind, quint64 targetId);
	void closeRequested();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private Q_SLOTS:
	void onQueryChanged(const QString &text);
	void onItemActivated(QListWidgetItem *item);
	void refreshResults();

private:
	enum class SearchMode
	{
		Text,
		VariableRefs,
		FunctionRefs,
		EventDispatcherRefs
	};

	void scheduleRefresh();
	void updateHeaderText(int matchCount);
	void activateItem(QListWidgetItem *item);

	BlueprintGraphModel *m_model = nullptr;
	SearchMode m_mode = SearchMode::Text;
	QString m_symbolId;
	bool m_updatingQuery = false;
	bool m_refreshQueued = false;

	QLabel *m_titleLabel = nullptr;
	QLabel *m_countLabel = nullptr;
	QToolButton *m_textSearchBtn = nullptr;
	QLineEdit *m_queryEdit = nullptr;
	QListWidget *m_list = nullptr;
};

} // namespace LogicGraph::Editor
