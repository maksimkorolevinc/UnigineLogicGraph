#pragma once

#include <QLineEdit>
#include <QTabWidget>
#include <QTreeWidget>
#include <QWidget>

namespace LogicGraph
{

namespace Editor
{
class BlueprintGraphModel;
}

inline constexpr const char *kNodeTypeMimeFormat = "application/x-logicgraph-node-type";

class DraggableNodeTree final : public QTreeWidget
{
	Q_OBJECT
public:
	explicit DraggableNodeTree(QWidget *parent = nullptr);

protected:
	QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override;
	QStringList mimeTypes() const override;
};

class DraggableScriptTree final : public QTreeWidget
{
	Q_OBJECT
public:
	explicit DraggableScriptTree(QWidget *parent = nullptr);

protected:
	QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override;
	QStringList mimeTypes() const override;
};

class NodePaletteWidget final : public QWidget
{
	Q_OBJECT

public:
	explicit NodePaletteWidget(
		Editor::BlueprintGraphModel *model,
		QWidget *parent = nullptr);

public Q_SLOTS:
	void reloadCatalog();
	void refreshProjectBlueprints();
	void refreshProjectScripts();
	void detachModel();

Q_SIGNALS:
	void nodeDoubleClicked(const QString &descriptorId);
	void blueprintDoubleClicked(const QString &ugraphFilePath);
	void newBlueprintRequested();
	void scriptDoubleClicked(const QString &scriptFilePath);
	void indexProjectRequested();

private Q_SLOTS:
	void onNodeFilterChanged(const QString &text);
	void onBlueprintFilterChanged(const QString &text);
	void onScriptFilterChanged(const QString &text);
	void onNodeItemDoubleClicked(QTreeWidgetItem *item, int column);
	void onBlueprintItemDoubleClicked(QTreeWidgetItem *item, int column);
	void onBlueprintContextMenu(const QPoint &pos);
	void onScriptItemDoubleClicked(QTreeWidgetItem *item, int column);

private:
	void populateNodes();

	Editor::BlueprintGraphModel *m_model = nullptr;
	QTabWidget *m_tabs = nullptr;
	QLineEdit *m_nodeSearchBox = nullptr;
	DraggableNodeTree *m_nodeTree = nullptr;

	QLineEdit *m_blueprintSearchBox = nullptr;
	QTreeWidget *m_blueprintTree = nullptr;

	QLineEdit *m_scriptSearchBox = nullptr;
	DraggableScriptTree *m_scriptTree = nullptr;
};

} // namespace LogicGraph
