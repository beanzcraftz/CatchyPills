#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QWebSocket>

class QTimer;

namespace catchypills::app {
class ConfigManager;
}

namespace catchypills::ha {

/**
 * Persistent Home Assistant WebSocket client using subscribe_entities for
 * real-time state updates, 30s heartbeat pings, and exponential-backoff
 * auto-reconnect.
 */
class HAWebSocketClient final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool haConnected READ isConnected NOTIFY connectionStateChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectionStateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY connectionStateChanged)

public:
    struct EntityState {
        QString state;
        QJsonObject attributes;
        QDateTime lastUpdated;
    };

    explicit HAWebSocketClient(const app::ConfigManager *config, QObject *parent = nullptr);
    ~HAWebSocketClient() override;

    bool isConnected() const noexcept { return m_connected; }
    QString statusText() const { return m_statusText; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void forceRefresh();
    Q_INVOKABLE void reloadConfig();

Q_SIGNALS:
    void connectionStateChanged();
    void initialStatesReceived();
    void entityStateUpdated(const QString &entityId,
                            const QString &state,
                            const QJsonObject &attributes,
                            const QDateTime &lastUpdated);

private Q_SLOTS:
    void onConnected();
    void onDisconnected();
    void onTextMessageReceived(const QString &message);
    void onSocketError(QAbstractSocket::SocketError error);
    void sendHeartbeat();

private:
    QString resolveWsUrl() const;
    QString resolveApiKey() const;
    QStringList buildEntityList() const;
    void connectSocket();
    void scheduleReconnect();
    void sendSubscribeEntities();
    void handleEventPayload(const QJsonObject &eventObj);
    void setConnectionState(bool connected, const QString &status);
    static QDateTime parseHaTimestamp(const QJsonValue &val);

    const app::ConfigManager *m_config{nullptr};
    QWebSocket m_socket;
    QTimer *m_heartbeatTimer{nullptr};
    QTimer *m_reconnectTimer{nullptr};
    QHash<QString, EntityState> m_states;

    int m_nextId{1};
    int m_subscriptionId{-1};
    int m_backoffIndex{0};
    bool m_connected{false};
    bool m_intentionalClose{false};
    QString m_statusText{QStringLiteral("Disconnected")};
};

} // namespace catchypills::ha
