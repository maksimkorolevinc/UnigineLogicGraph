#pragma once

#include <editor/UniginePlugin.h>

#include <QObject>
#include <QPointer>

class QAction;

namespace LogicGraph
{

class LogicGraphWindow;

class LogicGraphPlugin final : public QObject, public ::UnigineEditor::Plugin
{
	Q_OBJECT
	Q_PLUGIN_METADATA(IID UNIGINE_EDITOR_PLUGIN_IID FILE "LogicGraphPlugin.json")
	Q_INTERFACES(UnigineEditor::Plugin)

public:
	LogicGraphPlugin();
	~LogicGraphPlugin() override;

	bool init() override;
	void shutdown() override;

private Q_SLOTS:
	void onToggleWindow(bool checked);
	void onWindowShown(QWidget *widget);
	void onWindowHidden(QWidget *widget);
	void onCreateBlueprintAsset();

private:
	QPointer<LogicGraphWindow> m_window;
	QPointer<QAction> m_windowAction;
	QPointer<QAction> m_createGraphAction;
};

} // namespace LogicGraph
