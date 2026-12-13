#pragma once

#include <QtNodes/Definitions>

#include <QJsonValue>
#include <QSize>
#include <QString>
#include <QWidget>

#include <functional>

class QScrollArea;

namespace LogicGraph::Editor
{

class BlueprintGraphModel;

class DetailsPanel final : public QWidget
{
	Q_OBJECT

public:
	explicit DetailsPanel(BlueprintGraphModel *model, QWidget *parent = nullptr);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

public Q_SLOTS:
	void inspectNode(QtNodes::NodeId nodeId);
	void inspectVariable(const QString &variableId);
	void inspectFunction(const QString &graphId);
	void inspectEventDispatcher(const QString &dispatcherId);
	void inspectCommentBox(quint64 commentId);
	void inspectClassSettings();
	void refresh();
	void detachModel();

Q_SIGNALS:
	void compileRequested();
	void attachRequested();

private:
	enum class Mode
	{
		ClassSettings,
		Variable,
		Function,
		EventDispatcher,
		CommentBox,
		Node
	};

	void rebuildUi();
	QWidget *createValueEditor(
		const QString &typeId,
		const QJsonValue &initialValue,
		std::function<void(const QJsonValue &)> onChanged);

	BlueprintGraphModel *m_model = nullptr;
	QScrollArea *m_scroll = nullptr;
	Mode m_mode = Mode::ClassSettings;
	QtNodes::NodeId m_nodeId = QtNodes::InvalidNodeId;
	QString m_variableId;
	QString m_functionGraphId;
	QString m_dispatcherId;
	quint64 m_commentId = 0;
	bool m_updatingFromUi = false;
};

} // namespace LogicGraph::Editor
