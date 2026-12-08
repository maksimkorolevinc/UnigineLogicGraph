#pragma once

#include <QtNodes/NodeDelegateModelRegistry>

#include <QLineEdit>
#include <QTabWidget>
#include <QTreeWidget>
#include <QWidget>

#include <memory>

namespace LogicGraph
{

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
		std::shared_ptr<QtNodes::NodeDelegateModelRegistry> registry,
		QWidget *parent = nullptr);

public Q_SLOTS:
	void refreshProjectScripts();

Q_SIGNALS:
	void nodeDoubleClicked(const QString &nodeTypeName);
	void scriptDoubleClicked(const QString &scriptFilePath);

private Q_SLOTS:
	void onNodeFilterChanged(const QString &text);
	void onScriptFilterChanged(const QString &text);
	void onNodeItemDoubleClicked(QTreeWidgetItem *item, int column);
	void onScriptItemDoubleClicked(QTreeWidgetItem *item, int column);

private:
	void populateNodes(const std::shared_ptr<QtNodes::NodeDelegateModelRegistry> &registry);

private:
	QTabWidget *m_tabs = nullptr;
	QLineEdit *m_nodeSearchBox = nullptr;
	DraggableNodeTree *m_nodeTree = nullptr;

	QLineEdit *m_scriptSearchBox = nullptr;
	DraggableScriptTree *m_scriptTree = nullptr;
};

} // namespace LogicGraph
