#pragma once

#include <QListWidget>
#include <QString>
#include <QWidget>

namespace LogicGraph::Editor
{

class BlueprintGraphModel;

class DraggableVariableList final : public QListWidget
{
	Q_OBJECT
public:
	explicit DraggableVariableList(QWidget *parent = nullptr);

protected:
	QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
	QStringList mimeTypes() const override;
};

class DraggableFunctionList final : public QListWidget
{
	Q_OBJECT
public:
	explicit DraggableFunctionList(QWidget *parent = nullptr);

protected:
	QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
	QStringList mimeTypes() const override;
};

class DraggableEventList final : public QListWidget
{
	Q_OBJECT
public:
	explicit DraggableEventList(QWidget *parent = nullptr);

protected:
	QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
	QStringList mimeTypes() const override;
};

class MyBlueprintPanel final : public QWidget
{
	Q_OBJECT

public:
	explicit MyBlueprintPanel(BlueprintGraphModel *model, QWidget *parent = nullptr);

public Q_SLOTS:
	void refresh();
	void detachModel();

Q_SIGNALS:
	void variableSelected(const QString &variableId);
	void variableDoubleClicked(const QString &variableId);
	void functionSelected(const QString &graphId);
	void functionOpenRequested(const QString &graphId);
	void eventDispatcherSelected(const QString &dispatcherId);
	void eventDispatcherDoubleClicked(const QString &dispatcherId);
	void classSettingsRequested();
	void findVariableReferencesRequested(const QString &variableId);
	void findFunctionReferencesRequested(const QString &graphId);
	void findEventDispatcherReferencesRequested(const QString &dispatcherId);

private Q_SLOTS:
	void onAddFunction();
	void onRemoveSelectedFunction();
	void onFunctionSelectionChanged();
	void onFunctionItemDoubleClicked(QListWidgetItem *item);
	void onAddEventDispatcher();
	void onRemoveSelectedEventDispatcher();
	void onEventSelectionChanged();
	void onEventItemDoubleClicked(QListWidgetItem *item);
	void onAddVariable();
	void onRemoveSelectedVariable();
	void onSelectionChanged();
	void onItemDoubleClicked(QListWidgetItem *item);
	void onFunctionContextMenu(const QPoint &pos);
	void onEventContextMenu(const QPoint &pos);
	void onVariableContextMenu(const QPoint &pos);

private:
	BlueprintGraphModel *m_model = nullptr;
	DraggableFunctionList *m_funcList = nullptr;
	DraggableEventList *m_eventList = nullptr;
	DraggableVariableList *m_list = nullptr;
};

} // namespace LogicGraph::Editor
