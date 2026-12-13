#include "BlueprintDebugServer.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QTcpServer>
#include <QTcpSocket>

#include <algorithm>

namespace LogicGraph::Editor
{

BlueprintDebugServer::BlueprintDebugServer(QObject *parent)
	: QObject(parent)
{
}

BlueprintDebugServer::~BlueprintDebugServer()
{
	stop();
}

bool BlueprintDebugServer::start(quint16 port)
{
	if (m_server && m_server->isListening())
		return true;

	if (!m_server)
	{
		m_server = new QTcpServer(this);
		connect(m_server, &QTcpServer::newConnection, this, &BlueprintDebugServer::onNewConnection);
	}

	return m_server->listen(QHostAddress::LocalHost, port);
}

void BlueprintDebugServer::stop()
{
	for (ClientSession &client : m_clients)
	{
		if (!client.socket)
			continue;
		client.socket->disconnect(this);
		if (client.info.paused && client.socket->state() == QAbstractSocket::ConnectedState)
		{
			client.socket->write("CONTINUE\n");
			client.socket->flush();
		}
		client.socket->close();
		client.socket->deleteLater();
		client.socket = nullptr;
	}
	m_clients.clear();

	if (m_server)
	{
		m_server->close();
		delete m_server;
		m_server = nullptr;
	}
}

bool BlueprintDebugServer::isListening() const
{
	return m_server && m_server->isListening();
}

quint16 BlueprintDebugServer::serverPort() const
{
	return (m_server && m_server->isListening()) ? m_server->serverPort() : 0;
}

void BlueprintDebugServer::setBreakpoints(const QString &className, const QStringList &bpKeys)
{
	if (className.isEmpty())
		return;
	m_breakpointsByClass[className] = bpKeys;
	const QByteArray cmd = ("BPS " + bpKeys.join(QLatin1Char(',')) + "\n").toUtf8();
	for (ClientSession &client : m_clients)
	{
		if (client.identified && client.info.className == className)
			sendCommand(client.socket, cmd);
	}
}

void BlueprintDebugServer::continueInstance(const QString &className, qint64 instanceId)
{
	std::vector<qint64> resumedIds;
	for (ClientSession &client : m_clients)
	{
		if (!client.identified || client.info.className != className || !client.info.paused)
			continue;
		if (instanceId != 0 && client.info.instanceId != instanceId)
			continue;
		client.info.paused = false;
		client.info.pausedNodeId = 0;
		client.info.pausedGraphId.clear();
		client.info.pausedVars.clear();
		sendCommand(client.socket, QByteArrayLiteral("CONTINUE\n"));
		resumedIds.push_back(client.info.instanceId);
	}
	for (qint64 id : resumedIds)
		Q_EMIT executionResumed(className, id);
	if (!resumedIds.empty())
		Q_EMIT instancesChanged();
}

void BlueprintDebugServer::stepInstance(const QString &className, qint64 instanceId)
{
	for (ClientSession &client : m_clients)
	{
		if (!client.identified || client.info.className != className || !client.info.paused)
			continue;
		if (instanceId != 0 && client.info.instanceId != instanceId)
			continue;
		const qint64 id = client.info.instanceId;
		client.info.paused = false;
		client.info.pausedNodeId = 0;
		client.info.pausedGraphId.clear();
		client.info.pausedVars.clear();
		sendCommand(client.socket, QByteArrayLiteral("STEP\n"));
		Q_EMIT executionResumed(className, id);
		Q_EMIT instancesChanged();
		return;
	}
}

std::vector<DebugInstanceInfo> BlueprintDebugServer::instancesForClass(const QString &className) const
{
	std::vector<DebugInstanceInfo> out;
	for (const ClientSession &client : m_clients)
	{
		if (client.identified && client.info.className == className)
			out.push_back(client.info);
	}
	return out;
}

std::optional<DebugInstanceInfo> BlueprintDebugServer::pausedInstanceForClass(
	const QString &className,
	qint64 filterInstanceId) const
{
	for (const ClientSession &client : m_clients)
	{
		if (!client.identified || client.info.className != className || !client.info.paused)
			continue;
		if (filterInstanceId != 0 && client.info.instanceId != filterInstanceId)
			continue;
		return client.info;
	}
	return std::nullopt;
}

void BlueprintDebugServer::onNewConnection()
{
	if (!m_server)
		return;
	while (QTcpSocket *sock = m_server->nextPendingConnection())
	{
		sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
		ClientSession session;
		session.socket = sock;
		m_clients.push_back(std::move(session));

		connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
			onClientReadyRead(sock);
		});
		connect(sock, &QTcpSocket::disconnected, this, [this, sock]() {
			onClientDisconnected(sock);
		});
	}
}

void BlueprintDebugServer::onClientReadyRead(QTcpSocket *socket)
{
	if (!socket)
		return;
	const QByteArray chunk = socket->readAll();
	if (chunk.isEmpty())
		return;

	// Find session by socket (store lines before processing to stay safe if reentrant)
	std::vector<QByteArray> lines;
	for (ClientSession &client : m_clients)
	{
		if (client.socket != socket)
			continue;
		client.rxBuf.append(chunk);
		int nl = -1;
		while ((nl = client.rxBuf.indexOf('\n')) >= 0)
		{
			QByteArray line = client.rxBuf.left(nl).trimmed();
			client.rxBuf.remove(0, nl + 1);
			if (!line.isEmpty())
				lines.push_back(std::move(line));
		}
		break;
	}

	for (const QByteArray &line : lines)
	{
		auto it = std::find_if(m_clients.begin(), m_clients.end(), [socket](const ClientSession &c) {
			return c.socket == socket;
		});
		if (it == m_clients.end())
			break;
		processLine(*it, line);
	}
}

void BlueprintDebugServer::onClientDisconnected(QTcpSocket *socket)
{
	const auto it = std::find_if(m_clients.begin(), m_clients.end(), [socket](const ClientSession &c) {
		return c.socket == socket;
	});
	if (it == m_clients.end())
		return;

	const bool wasIdentified = it->identified;
	const bool wasPaused = it->info.paused;
	const QString cls = it->info.className;
	const qint64 id = it->info.instanceId;

	if (it->socket)
	{
		it->socket->disconnect(this);
		it->socket->deleteLater();
	}
	m_clients.erase(it);

	if (wasIdentified && wasPaused)
		Q_EMIT executionResumed(cls, id);
	if (wasIdentified)
		Q_EMIT instancesChanged();
}

void BlueprintDebugServer::processLine(ClientSession &client, const QByteArray &line)
{
	QJsonParseError err{};
	const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject())
		return;

	const QJsonObject obj = doc.object();
	const QString type = obj.value(QStringLiteral("t")).toString();
	const QString cls = obj.value(QStringLiteral("c")).toString();
	const qint64 instId = obj.value(QStringLiteral("i")).toInteger(0);

	if (!cls.isEmpty())
		client.info.className = cls;
	if (instId != 0)
		client.info.instanceId = instId;
	if (const QString nodeName = obj.value(QStringLiteral("n")).toString(); !nodeName.isEmpty())
		client.info.nodeName = nodeName;

	if (type == QStringLiteral("hello"))
	{
		client.identified = !client.info.className.isEmpty();
		if (client.identified)
		{
			const QStringList bps = m_breakpointsByClass.value(client.info.className);
			sendCommand(client.socket, ("BPS " + bps.join(QLatin1Char(',')) + "\n").toUtf8());
			Q_EMIT instancesChanged();
		}
		return;
	}

	if (!client.identified && !client.info.className.isEmpty())
	{
		client.identified = true;
		const QStringList bps = m_breakpointsByClass.value(client.info.className);
		sendCommand(client.socket, ("BPS " + bps.join(QLatin1Char(',')) + "\n").toUtf8());
		Q_EMIT instancesChanged();
	}

	if (type == QStringLiteral("exec"))
	{
		const QString graphId = obj.value(QStringLiteral("g")).toString();
		const quint64 fromNode = static_cast<quint64>(obj.value(QStringLiteral("fn")).toInteger(0));
		const QString fromPin = obj.value(QStringLiteral("fp")).toString();
		const quint64 toNode = static_cast<quint64>(obj.value(QStringLiteral("tn")).toInteger(0));
		const QString toPin = obj.value(QStringLiteral("tp")).toString();
		Q_EMIT executionTraced(client.info.className, client.info.instanceId, graphId, fromNode, fromPin, toNode, toPin);
	}
	else if (type == QStringLiteral("paused"))
	{
		client.info.paused = true;
		client.info.pausedGraphId = obj.value(QStringLiteral("g")).toString();
		client.info.pausedNodeId = static_cast<quint64>(obj.value(QStringLiteral("id")).toInteger(0));
		client.info.pausedVars.clear();
		const QJsonObject varsObj = obj.value(QStringLiteral("vars")).toObject();
		for (auto vit = varsObj.constBegin(); vit != varsObj.constEnd(); ++vit)
			client.info.pausedVars.insert(vit.key(), vit.value().toString());
		Q_EMIT instancesChanged();
		Q_EMIT executionPaused(client.info);
	}
	else if (type == QStringLiteral("bye"))
	{
		const bool wasPaused = client.info.paused;
		const QString byeCls = client.info.className;
		const qint64 byeId = client.info.instanceId;
		client.info.paused = false;
		if (wasPaused)
			Q_EMIT executionResumed(byeCls, byeId);
		Q_EMIT instancesChanged();
	}
}

void BlueprintDebugServer::sendCommand(QTcpSocket *socket, const QByteArray &cmdLine)
{
	if (!socket || socket->state() != QAbstractSocket::ConnectedState)
		return;
	socket->write(cmdLine);
	socket->flush();
}

} // namespace LogicGraph::Editor
