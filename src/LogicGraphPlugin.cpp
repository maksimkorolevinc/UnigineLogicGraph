#include "LogicGraphPlugin.h"
#include "LogicGraphWindow.h"

#include <UnigineLog.h>
#include <editor/UnigineConstants.h>
#include <editor/UnigineWindowManager.h>

#include <QAction>
#include <QMenu>

namespace LogicGraph
{

using UnigineEditor::WindowManager;

LogicGraphPlugin::LogicGraphPlugin() = default;
LogicGraphPlugin::~LogicGraphPlugin() = default;

bool LogicGraphPlugin::init()
{
	m_window = new LogicGraphWindow();
	m_window->setObjectName(QStringLiteral("LogicGraphEditorWindow"));
	m_window->setWindowTitle(QStringLiteral("Logic Graph"));

	WindowManager::add(m_window, WindowManager::LAST_USED_AREA);
	WindowManager::show(m_window);

	if (QMenu *windowsMenu = WindowManager::findMenu(UnigineEditor::Constants::MM_WINDOWS))
	{
		m_windowAction = windowsMenu->addAction(QStringLiteral("Logic Graph"));
		m_windowAction->setCheckable(true);
		m_windowAction->setChecked(WindowManager::isVisible(m_window));
		connect(m_windowAction, &QAction::triggered, this, &LogicGraphPlugin::onToggleWindow);
	}

	if (QMenu *createMenu = WindowManager::findMenu(UnigineEditor::Constants::MM_CREATE))
	{
		m_createGraphAction = createMenu->addAction(QStringLiteral("Blueprint Graph..."));
		connect(m_createGraphAction, &QAction::triggered, this, &LogicGraphPlugin::onCreateBlueprintAsset);
	}

	connect(WindowManager::instance(), &WindowManager::windowShown, this, &LogicGraphPlugin::onWindowShown);
	connect(WindowManager::instance(), &WindowManager::windowHidden, this, &LogicGraphPlugin::onWindowHidden);

	Unigine::Log::message("[LogicGraph] Editor plugin initialized.\n");
	return true;
}

void LogicGraphPlugin::shutdown()
{
	if (WindowManager::instance())
		disconnect(WindowManager::instance(), nullptr, this, nullptr);

	if (m_windowAction)
	{
		if (QMenu *windowsMenu = WindowManager::findMenu(UnigineEditor::Constants::MM_WINDOWS))
		{
			windowsMenu->removeAction(m_windowAction);
		}
		if (m_windowAction)
		{
			delete m_windowAction;
			m_windowAction = nullptr;
		}
	}

	if (m_createGraphAction)
	{
		if (QMenu *createMenu = WindowManager::findMenu(UnigineEditor::Constants::MM_CREATE))
		{
			createMenu->removeAction(m_createGraphAction);
		}
		if (m_createGraphAction)
		{
			delete m_createGraphAction;
			m_createGraphAction = nullptr;
		}
	}

	if (m_window)
	{
		m_window->disconnect(this);
		if (WindowManager::has(m_window))
		{
			WindowManager::remove(m_window);
		}
		if (m_window)
		{
			delete m_window;
			m_window = nullptr;
		}
	}

	Unigine::Log::message("[LogicGraph] Editor plugin shut down.\n");
}

void LogicGraphPlugin::onToggleWindow(bool checked)
{
	if (!m_window)
		return;

	if (checked)
	{
		WindowManager::show(m_window);
		WindowManager::activate(m_window);
	}
	else
	{
		WindowManager::hide(m_window);
	}
}

void LogicGraphPlugin::onWindowShown(QWidget *widget)
{
	if (widget == m_window && m_windowAction)
	{
		const bool prev = m_windowAction->blockSignals(true);
		m_windowAction->setChecked(true);
		m_windowAction->blockSignals(prev);
	}
}

void LogicGraphPlugin::onWindowHidden(QWidget *widget)
{
	if (widget == m_window && m_windowAction)
	{
		const bool prev = m_windowAction->blockSignals(true);
		m_windowAction->setChecked(false);
		m_windowAction->blockSignals(prev);
	}
}

void LogicGraphPlugin::onCreateBlueprintAsset()
{
	if (!m_window)
		return;
	WindowManager::show(m_window);
	WindowManager::activate(m_window);
	m_window->onCreateNewGraphAsset();
}

} // namespace LogicGraph
