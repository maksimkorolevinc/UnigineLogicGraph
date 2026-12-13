#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <optional>
#include <vector>

class QTcpServer;
class QTcpSocket;

namespace LogicGraph::Editor
{

struct DebugInstanceInfo
{
	qint64 instanceId = 0;
	QString className;
	QString nodeName;
	bool paused = false;
	QString pausedGraphId;
	quint64 pausedNodeId = 0;
	QHash<QString, QString> pausedVars;
};

class BlueprintDebugServer final : public QObject
{
	Q_OBJECT

public:
	static constexpr quint16 kDefaultDebugPort = 47891;

	explicit BlueprintDebugServer(QObject *parent = nullptr);
	~BlueprintDebugServer() override;

	bool start(quint16 port = kDefaultDebugPort);
	void stop();
	bool isListening() const;
	quint16 serverPort() const;

	void setBreakpoints(const QString &className, const QStringList &bpKeys);
	void continueInstance(const QString &className, qint64 instanceId = 0);
	void stepInstance(const QString &className, qint64 instanceId = 0);

	std::vector<DebugInstanceInfo> instancesForClass(const QString &className) const;
	std::optional<DebugInstanceInfo> pausedInstanceForClass(
		const QString &className,
		qint64 filterInstanceId = 0) const;

Q_SIGNALS:
	void instancesChanged();
	void executionTraced(
		const QString &className,
		qint64 instanceId,
		const QString &graphId,
		quint64 fromNodeId,
		const QString &fromPinId,
		quint64 toNodeId,
		const QString &toPinId);
	void executionPaused(const LogicGraph::Editor::DebugInstanceInfo &info);
	void executionResumed(const QString &className, qint64 instanceId);

private Q_SLOTS:
	void onNewConnection();
	void onClientReadyRead(QTcpSocket *socket);
	void onClientDisconnected(QTcpSocket *socket);

private:
	struct ClientSession
	{
		QTcpSocket *socket = nullptr;
		QByteArray rxBuf;
		DebugInstanceInfo info;
		bool identified = false;
	};

	void processLine(ClientSession &client, const QByteArray &line);
	void sendCommand(QTcpSocket *socket, const QByteArray &cmdLine);

	QTcpServer *m_server = nullptr;
	std::vector<ClientSession> m_clients;
	QHash<QString, QStringList> m_breakpointsByClass;
};

} // namespace LogicGraph::Editor
