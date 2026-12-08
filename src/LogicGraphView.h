#pragma once

#include <QtNodes/GraphicsView>

#include <QPointF>
#include <QStringList>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QMimeData;

namespace LogicGraph
{

class LogicGraphView final : public QtNodes::GraphicsView
{
	Q_OBJECT

public:
	explicit LogicGraphView(QtNodes::BasicGraphicsScene *scene, QWidget *parent = nullptr);
	~LogicGraphView() override = default;

Q_SIGNALS:
	void nodeTypeDropped(const QString &nodeType, const QPointF &scenePos);
	void csharpFilesDropped(const QStringList &filePaths, const QPointF &scenePos);
	void graphFileDropped(const QString &filePath);

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	static bool canAcceptMime(const QMimeData *mime);
	static QStringList extractPathsFromMime(const QMimeData *mime);
	static QString resolveUnigineOrLocalPath(const QString &candidate);
};

} // namespace LogicGraph
