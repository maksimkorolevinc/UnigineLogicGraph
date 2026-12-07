#include "UnigineNodes.h"

#include <UnigineLog.h>
#include <UnigineMathLib.h>
#include <UnigineNode.h>
#include <editor/UnigineSelection.h>
#include <editor/UnigineSelector.h>

#include <QVBoxLayout>

namespace LogicGraph
{

namespace
{

QLabel *createReadoutLabel(const QString &initialText)
{
	auto *label = new QLabel(initialText);
	label->setAlignment(Qt::AlignCenter);
	label->setMinimumWidth(96);
	label->setStyleSheet(QStringLiteral(
		"QLabel { background: #1e2024; color: #e8ecf2; border: 1px solid #3c424d; "
		"border-radius: 3px; padding: 3px 6px; font-family: Consolas, monospace; }"));
	return label;
}

} // namespace

// ---- DisplayFloatNodeModel ----

unsigned int DisplayFloatNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 0;
}

QtNodes::NodeDataType DisplayFloatNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return FloatData().type();
}

QString DisplayFloatNodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("In");
}

void DisplayFloatNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	auto f = std::dynamic_pointer_cast<FloatData>(data);
	m_text = f ? f->toDisplayString() : QStringLiteral("—");
	if (m_label)
		m_label->setText(m_text);
}

QWidget *DisplayFloatNodeModel::embeddedWidget()
{
	if (!m_label)
		m_label = createReadoutLabel(m_text);
	return m_label;
}

// ---- DisplayBoolNodeModel ----

unsigned int DisplayBoolNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 0;
}

QtNodes::NodeDataType DisplayBoolNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return BoolData().type();
}

QString DisplayBoolNodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("In");
}

void DisplayBoolNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	auto b = std::dynamic_pointer_cast<BoolData>(data);
	m_text = b ? b->toDisplayString() : QStringLiteral("—");
	if (m_label)
		m_label->setText(m_text);
}

QWidget *DisplayBoolNodeModel::embeddedWidget()
{
	if (!m_label)
		m_label = createReadoutLabel(m_text);
	return m_label;
}

// ---- DisplayVec3NodeModel ----

unsigned int DisplayVec3NodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 0;
}

QtNodes::NodeDataType DisplayVec3NodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return Vec3Data().type();
}

QString DisplayVec3NodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Vec3");
}

void DisplayVec3NodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	auto v = std::dynamic_pointer_cast<Vec3Data>(data);
	m_text = v ? v->toDisplayString() : QStringLiteral("—");
	if (m_label)
		m_label->setText(m_text);
}

QWidget *DisplayVec3NodeModel::embeddedWidget()
{
	if (!m_label)
	{
		m_label = createReadoutLabel(m_text);
		m_label->setMinimumWidth(148);
	}
	return m_label;
}

// ---- LogToConsoleNodeModel ----

unsigned int LogToConsoleNodeModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 0;
}

QtNodes::NodeDataType LogToConsoleNodeModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return StringData().type();
}

QString LogToConsoleNodeModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("Message");
}

void LogToConsoleNodeModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_message = std::dynamic_pointer_cast<StringData>(data);
}

QWidget *LogToConsoleNodeModel::embeddedWidget()
{
	if (!m_button)
	{
		m_button = new QPushButton(QStringLiteral("Print to Log"));
		connect(m_button, &QPushButton::clicked, this, &LogToConsoleNodeModel::executeLog);
	}
	return m_button;
}

void LogToConsoleNodeModel::executeLog()
{
	auto msg = m_message.lock();
	const QByteArray utf8 = (msg ? msg->value() : QStringLiteral("<empty>")).toUtf8();
	Unigine::Log::message("[LogicGraph] %s\n", utf8.constData());
}

// ---- SelectedNodeInfoModel ----

SelectedNodeInfoModel::SelectedNodeInfoModel()
{
	if (auto *selection = UnigineEditor::Selection::instance())
	{
		connect(selection,
			&UnigineEditor::Selection::changed,
			this,
			&SelectedNodeInfoModel::refreshFromSelection);
		refreshFromSelection();
	}
}

unsigned int SelectedNodeInfoModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::Out ? 2 : 0;
}

QtNodes::NodeDataType SelectedNodeInfoModel::dataType(QtNodes::PortType, QtNodes::PortIndex portIndex) const
{
	return portIndex == 0 ? StringData().type() : Vec3Data().type();
}

QString SelectedNodeInfoModel::portCaption(QtNodes::PortType, QtNodes::PortIndex portIndex) const
{
	return portIndex == 0 ? QStringLiteral("Name") : QStringLiteral("World Pos");
}

std::shared_ptr<QtNodes::NodeData> SelectedNodeInfoModel::outData(QtNodes::PortIndex port)
{
	if (port == 0)
		return m_nodeName;
	if (port == 1)
		return m_worldPos;
	return nullptr;
}

QWidget *SelectedNodeInfoModel::embeddedWidget()
{
	if (!m_container)
	{
		m_container = new QWidget();
		auto *layout = new QVBoxLayout(m_container);
		layout->setContentsMargins(2, 2, 2, 2);
		layout->setSpacing(4);

		m_statusLabel = createReadoutLabel(
			m_nodeName ? m_nodeName->value() : QStringLiteral("<none>"));
		auto *refreshBtn = new QPushButton(QStringLiteral("Refresh"), m_container);
		connect(refreshBtn, &QPushButton::clicked, this, &SelectedNodeInfoModel::refreshFromSelection);

		layout->addWidget(m_statusLabel);
		layout->addWidget(refreshBtn);
	}
	return m_container;
}

void SelectedNodeInfoModel::refreshFromSelection()
{
	const auto *selector = UnigineEditor::Selection::getSelectorNodes();
	if (selector && !selector->empty())
	{
		const auto &nodes = selector->getNodes();
		if (!nodes.empty() && nodes[0])
		{
			const Unigine::NodePtr &node = nodes[0];
			const QString name = QString::fromUtf8(node->getName());
			const Unigine::Math::Vec3 pos = node->getWorldPosition();

			m_nodeName = std::make_shared<StringData>(name.isEmpty() ? QStringLiteral("<unnamed>") : name);
			m_worldPos = std::make_shared<Vec3Data>(
				static_cast<double>(pos.x),
				static_cast<double>(pos.y),
				static_cast<double>(pos.z));

			if (m_statusLabel)
				m_statusLabel->setText(m_nodeName->value());

			Q_EMIT dataUpdated(0);
			Q_EMIT dataUpdated(1);
			return;
		}
	}

	m_nodeName.reset();
	m_worldPos.reset();
	if (m_statusLabel)
		m_statusLabel->setText(QStringLiteral("<none>"));
	Q_EMIT dataInvalidated(0);
	Q_EMIT dataInvalidated(1);
}

// ---- SetNodePositionModel ----

unsigned int SetNodePositionModel::nPorts(QtNodes::PortType portType) const
{
	return portType == QtNodes::PortType::In ? 1 : 0;
}

QtNodes::NodeDataType SetNodePositionModel::dataType(QtNodes::PortType, QtNodes::PortIndex) const
{
	return Vec3Data().type();
}

QString SetNodePositionModel::portCaption(QtNodes::PortType, QtNodes::PortIndex) const
{
	return QStringLiteral("World Pos");
}

void SetNodePositionModel::setInData(std::shared_ptr<QtNodes::NodeData> data, QtNodes::PortIndex)
{
	m_position = std::dynamic_pointer_cast<Vec3Data>(data);
}

QWidget *SetNodePositionModel::embeddedWidget()
{
	if (!m_applyButton)
	{
		m_applyButton = new QPushButton(QStringLiteral("Apply to Selected"));
		connect(m_applyButton, &QPushButton::clicked, this, &SetNodePositionModel::applyPosition);
	}
	return m_applyButton;
}

void SetNodePositionModel::applyPosition()
{
	auto pos = m_position.lock();
	if (!pos)
	{
		setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("No Vec3 connected")});
		return;
	}

	const auto *selector = UnigineEditor::Selection::getSelectorNodes();
	if (!selector || selector->empty())
	{
		setValidationState({QtNodes::NodeValidationState::State::Warning, QStringLiteral("No node selected in Editor")});
		return;
	}

	const Unigine::Math::Vec3 target(
		static_cast<Unigine::Math::Scalar>(pos->x()),
		static_cast<Unigine::Math::Scalar>(pos->y()),
		static_cast<Unigine::Math::Scalar>(pos->z()));

	for (const Unigine::NodePtr &node : selector->getNodes())
	{
		if (node)
			node->setWorldPosition(target);
	}

	setValidationState({QtNodes::NodeValidationState::State::Valid, QString()});
	Unigine::Log::message("[LogicGraph] Applied world position (%.3f, %.3f, %.3f) to %d selected node(s).\n",
		pos->x(), pos->y(), pos->z(), selector->size());
}

} // namespace LogicGraph
