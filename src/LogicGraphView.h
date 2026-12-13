#pragma once

#include <QtNodes/Definitions>
#include <QtNodes/GraphicsView>

#include <QPoint>
#include <QPointF>
#include <QString>
#include <QStringList>

class QContextMenuEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QKeyEvent;
class QMimeData;
class QMouseEvent;

namespace LogicGraph
{

inline constexpr const char *kVariableMimeFormat = "application/x-logicgraph-variable";
inline constexpr const char *kFunctionMimeFormat = "application/x-logicgraph-function";
inline constexpr const char *kEventDispatcherMimeFormat = "application/x-logicgraph-event-dispatcher";

class LogicGraphView final : public QtNodes::GraphicsView
{
	Q_OBJECT

public:
	explicit LogicGraphView(QtNodes::BasicGraphicsScene *scene, QWidget *parent = nullptr);
	~LogicGraphView() override = default;

Q_SIGNALS:
	void nodeTypeDropped(const QString &nodeType, const QPointF &scenePos);
	void variableDropped(const QString &variableId, const QPointF &scenePos);
	void functionDropped(const QString &graphId, const QPointF &scenePos);
	void eventDispatcherDropped(const QString &dispatcherId, const QPointF &scenePos);
	void csharpFilesDropped(const QStringList &filePaths, const QPointF &scenePos);
	void graphFileDropped(const QString &filePath);
	void draftConnectionDroppedOnCanvas(
		QtNodes::NodeId srcNodeId,
		QtNodes::PortType srcPortType,
		QtNodes::PortIndex srcPortIndex,
		const QPointF &scenePos,
		const QPoint &globalPos);
	void connectionDoubleClicked(QtNodes::ConnectionId const &connectionId, const QPointF &scenePos);
	void deleteSelectionRequested();
	void selectionContextMenuRequested(const QPointF &scenePos, const QPoint &globalPos);
	void dragGestureBoundary();

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	static bool canAcceptMime(const QMimeData *mime);
	static QStringList extractPathsFromMime(const QMimeData *mime);
	static QString resolveUnigineOrLocalPath(const QString &candidate);
};

} // namespace LogicGraph
