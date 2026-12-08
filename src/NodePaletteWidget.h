#pragma once

#include <QtNodes/NodeDelegateModelRegistry>

#include <QLineEdit>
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

class NodePaletteWidget final : public QWidget
{
	Q_OBJECT

public:
	explicit NodePaletteWidget(
		std::shared_ptr<QtNodes::NodeDelegateModelRegistry> registry,
		QWidget *parent = nullptr);

Q_SIGNALS:
	void nodeDoubleClicked(const QString &nodeTypeName);

private Q_SLOTS:
	void onFilterChanged(const QString &text);
	void onItemDoubleClicked(QTreeWidgetItem *item, int column);

private:
	void populate(const std::shared_ptr<QtNodes::NodeDelegateModelRegistry> &registry);

private:
	QLineEdit *m_searchBox = nullptr;
	DraggableNodeTree *m_tree = nullptr;
};

} // namespace LogicGraph
