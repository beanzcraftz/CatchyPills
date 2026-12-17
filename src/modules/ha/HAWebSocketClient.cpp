#include "HAWebSocketClient.hpp"

#include "app/ConfigManager.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <array>

namespace catchypills::ha {

namespace {

constexpr int kHeartbeatIntervalMs = 30000;
constexpr std::array<int, 4> kBackoffStepsMs{2000, 5000, 15000, 30000};

QString stripTrailingApiSuffix(QString url)
{
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    for (const char *suffix : {"/api/websocket", "/api/webhook", "/api/services", "/api/template", "/api"}) {
        const QString suffixStr = QString::fromLatin1(suffix);
        if (url.endsWith(suffixStr, Qt::CaseInsensitive)) {
            url.chop(suffixStr.size());
            break;
        }
    }
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    return url;
}

} // namespace

HAWebSocketClient::HAWebSocketClient(const app::ConfigManager *config, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_heartbeatTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
{
    m_heartbeatTimer->setInterval(kHeartbeatIntervalMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &HAWebSocketClient::sendHeartbeat);

    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &HAWebSocketClient::connectSocket);

    connect(&m_socket, &QWebSocket::connected, this, &HAWebSocketClient::onConnected);
    connect(&m_socket, &QWebSocket::disconnected, this, &HAWebSocketClient::onDisconnected);
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &HAWebSocketClient::onTextMessageReceived);
    connect(&m_socket, &QWebSocket::errorOccurred, this, &HAWebSocketClient::onSocketError);
}

HAWebSocketClient::~HAWebSocketClient()
{
    m_intentionalClose = true;
    m_heartbeatTimer->stop();
    m_reconnectTimer->stop();
    m_socket.close();
}

QString HAWebSocketClient::resolveWsUrl() const
{
    QString base;
    if (m_config) {
        base = m_config->envValue(QStringLiteral("IOT_HA_URL")).trimmed();
        if (base.isEmpty()) {
            base = m_config->envValue(QStringLiteral("IOT_WEBHOOK_BASE")).trimmed();
        }
    }
    if (base.isEmpty()) {
        base = QString::fromUtf8(qgetenv("IOT_HA_URL")).trimmed();
    }
    if (base.isEmpty()) {
        base = QString::fromUtf8(qgetenv("IOT_WEBHOOK_BASE")).trimmed();
    }
    if (base.isEmpty()) {
        base = QStringLiteral("http://192.168.1.244:8123");
    }

    base = stripTrailingApiSuffix(base);
    if (base.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        base.replace(0, 8, QStringLiteral("wss://"));
    } else if (base.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)) {
        base.replace(0, 7, QStringLiteral("ws://"));
    } else if (!base.startsWith(QLatin1String("ws://"), Qt::CaseInsensitive)
               && !base.startsWith(QLatin1String("wss://"), Qt::CaseInsensitive)) {
        base.prepend(QStringLiteral("ws://"));
    }
    return base + QStringLiteral("/api/websocket");
}

QString HAWebSocketClient::resolveApiKey() const
{
    QString key;
    if (m_config) {
        key = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (key.isEmpty()) {
            key = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (key.isEmpty()) {
            key = m_config->envValue(QStringLiteral("SOLAR_API_KEY")).trimmed();
        }
    }
    if (key.isEmpty()) {
        key = QString::fromUtf8(qgetenv("IOT_API_KEY")).trimmed();
    }
    if (key.isEmpty()) {
        key = QString::fromUtf8(qgetenv("IOT_WEBHOOK_TOKEN")).trimmed();
    }
    return key;
}

QStringList HAWebSocketClient::buildEntityList() const
{
    QSet<QString> entities{
        // Solar & Grid
        QStringLiteral("sensor.beans_residence_plant_power"),
        QStringLiteral("sensor.beans_residence_sensor_83128"),
        QStringLiteral("sensor.beans_residence_daily_yield_of_plant"),
        QStringLiteral("sensor.beans_residence_daily_load_consumption"),
        QStringLiteral("sensor.grid_export_power"),
        QStringLiteral("sensor.power_highest_peak_time_tomorrow"),
        QStringLiteral("sensor.energy_production_tomorrow"),
        // Bluetti AC180 / AC200
        QStringLiteral("sensor.ac200_battery_level"),
        QStringLiteral("sensor.ac200_total_input_power"),
        QStringLiteral("sensor.ac200_total_output_power"),
        QStringLiteral("switch.ac200_ac_output"),
        QStringLiteral("switch.ac200_dc_output"),
        // Weather
        QStringLiteral("weather.home"),
        // Office & House IoT / Climate
        QStringLiteral("light.office_olamp"),
        QStringLiteral("switch.office_socket"),
        QStringLiteral("fan.office_fan"),
        QStringLiteral("climate.office_greeac"),
        QStringLiteral("climate.melview_38_8d_3d_4b_c9_ae"),
    };

    if (m_config) {
        const QStringList envKeys{
            QStringLiteral("SOLAR_GEN_ENTITY"),
            QStringLiteral("SOLAR_LOAD_ENTITY"),
            QStringLiteral("SOLAR_DAILY_GEN_ENTITY"),
            QStringLiteral("SOLAR_DAILY_LOAD_ENTITY"),
            QStringLiteral("WEATHER_ENTITY"),
            QStringLiteral("IOT_ENTITY_OFFICE_LAMP"),
            QStringLiteral("IOT_ENTITY_OFFICE_OUTLET"),
            QStringLiteral("IOT_ENTITY_OFFICE_FAN"),
            QStringLiteral("IOT_ENTITY_OFFICE_AC"),
            QStringLiteral("IOT_ENTITY_MITSUBISHI_AC"),
        };
        for (const QString &k : envKeys) {
            const QString val = m_config->envValue(k).trimmed();
            if (!val.isEmpty() && val.contains(QLatin1Char('.'))) {
                entities.insert(val);
            }
        }
    }

    return QStringList(entities.begin(), entities.end());
}

void HAWebSocketClient::start()
{
    m_intentionalClose = false;
    m_backoffIndex = 0;
    connectSocket();
}

void HAWebSocketClient::forceRefresh()
{
    if (m_connected && m_socket.state() == QAbstractSocket::ConnectedState) {
        if (m_subscriptionId > 0) {
            QJsonObject unsub;
            unsub.insert(QStringLiteral("id"), m_nextId++);
            unsub.insert(QStringLiteral("type"), QStringLiteral("unsubscribe_events"));
            unsub.insert(QStringLiteral("subscription"), m_subscriptionId);
            m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(unsub).toJson(QJsonDocument::Compact)));
        }
        sendSubscribeEntities();
        return;
    }

    m_reconnectTimer->stop();
    m_backoffIndex = 0;
    connectSocket();
}

void HAWebSocketClient::reloadConfig()
{
    m_intentionalClose = true;
    m_heartbeatTimer->stop();
    m_reconnectTimer->stop();
    m_socket.abort();
    m_connected = false;
    m_subscriptionId = -1;
    m_intentionalClose = false;
    m_backoffIndex = 0;
    connectSocket();
}

void HAWebSocketClient::connectSocket()
{
    if (resolveApiKey().isEmpty()) {
        setConnectionState(false, QStringLiteral("Missing HA token"));
        return;
    }

    const QUrl url(resolveWsUrl());
    if (!url.isValid()) {
        setConnectionState(false, QStringLiteral("Invalid HA URL"));
        return;
    }

    if (m_socket.state() != QAbstractSocket::UnconnectedState) {
        m_socket.abort();
    }

    setConnectionState(false, QStringLiteral("Connecting..."));
    m_socket.open(url);
}

void HAWebSocketClient::onConnected()
{
    setConnectionState(false, QStringLiteral("Authenticating..."));
}

void HAWebSocketClient::onDisconnected()
{
    m_heartbeatTimer->stop();
    m_subscriptionId = -1;
    if (!m_intentionalClose) {
        scheduleReconnect();
    } else {
        setConnectionState(false, QStringLiteral("Disconnected"));
    }
}

void HAWebSocketClient::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    qWarning("HAWebSocketClient: socket error: %s", qPrintable(m_socket.errorString()));
    m_heartbeatTimer->stop();
    if (!m_intentionalClose && !m_reconnectTimer->isActive()) {
        scheduleReconnect();
    }
}

void HAWebSocketClient::scheduleReconnect()
{
    const int idx = std::min(m_backoffIndex, static_cast<int>(kBackoffStepsMs.size()) - 1);
    const int delayMs = kBackoffStepsMs[static_cast<std::size_t>(idx)];
    m_backoffIndex = std::min(m_backoffIndex + 1, static_cast<int>(kBackoffStepsMs.size()) - 1);

    setConnectionState(false, QStringLiteral("Reconnecting in %1s...").arg(delayMs / 1000));
    m_reconnectTimer->start(delayMs);
}

void HAWebSocketClient::sendHeartbeat()
{
    if (!m_connected || m_socket.state() != QAbstractSocket::ConnectedState) {
        return;
    }
    QJsonObject ping;
    ping.insert(QStringLiteral("id"), m_nextId++);
    ping.insert(QStringLiteral("type"), QStringLiteral("ping"));
    m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(ping).toJson(QJsonDocument::Compact)));
}

void HAWebSocketClient::sendSubscribeEntities()
{
    QJsonArray entityArray;
    for (const QString &entityId : buildEntityList()) {
        entityArray.append(entityId);
    }

    m_subscriptionId = m_nextId++;
    QJsonObject sub;
    sub.insert(QStringLiteral("id"), m_subscriptionId);
    sub.insert(QStringLiteral("type"), QStringLiteral("subscribe_entities"));
    sub.insert(QStringLiteral("entity_ids"), entityArray);
    m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(sub).toJson(QJsonDocument::Compact)));
}

void HAWebSocketClient::onTextMessageReceived(const QString &message)
{
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
    if (!doc.isObject()) {
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("auth_required")) {
        QJsonObject auth;
        auth.insert(QStringLiteral("type"), QStringLiteral("auth"));
        auth.insert(QStringLiteral("access_token"), resolveApiKey());
        m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(auth).toJson(QJsonDocument::Compact)));
        return;
    }

    if (type == QLatin1String("auth_ok")) {
        m_backoffIndex = 0;
        m_states.clear();
        setConnectionState(true, QStringLiteral("Connected"));
        m_heartbeatTimer->start();
        sendSubscribeEntities();
        return;
    }

    if (type == QLatin1String("auth_invalid")) {
        qWarning("HAWebSocketClient: authentication failed: %s",
                 qPrintable(obj.value(QStringLiteral("message")).toString()));
        m_intentionalClose = true;
        setConnectionState(false, QStringLiteral("Auth Failed"));
        m_socket.close();
        return;
    }

    if (type == QLatin1String("event")) {
        const QJsonObject eventObj = obj.value(QStringLiteral("event")).toObject();
        handleEventPayload(eventObj);
    }
}

void HAWebSocketClient::handleEventPayload(const QJsonObject &eventObj)
{
    // Initial snapshot: "a": { entity_id: { s, a, lc, lu } }
    if (eventObj.contains(QStringLiteral("a"))) {
        const QJsonObject addMap = eventObj.value(QStringLiteral("a")).toObject();
        for (auto it = addMap.constBegin(); it != addMap.constEnd(); ++it) {
            const QString entityId = it.key();
            const QJsonObject data = it.value().toObject();

            EntityState st;
            st.state = data.value(QStringLiteral("s")).toVariant().toString();
            st.attributes = data.value(QStringLiteral("a")).toObject();
            st.lastUpdated = parseHaTimestamp(data.value(QStringLiteral("lu")));
            if (!st.lastUpdated.isValid()) {
                st.lastUpdated = parseHaTimestamp(data.value(QStringLiteral("lc")));
            }
            if (!st.lastUpdated.isValid()) {
                st.lastUpdated = QDateTime::currentDateTime();
            }

            m_states.insert(entityId, st);
            Q_EMIT entityStateUpdated(entityId, st.state, st.attributes, st.lastUpdated);
        }
        Q_EMIT initialStatesReceived();
    }

    // Incremental diff: "c": { entity_id: { "+": { s, a, lc, lu }, "-": { a: [...] } } }
    if (eventObj.contains(QStringLiteral("c"))) {
        const QJsonObject changeMap = eventObj.value(QStringLiteral("c")).toObject();
        for (auto it = changeMap.constBegin(); it != changeMap.constEnd(); ++it) {
            const QString entityId = it.key();
            const QJsonObject diffObj = it.value().toObject();
            EntityState st = m_states.value(entityId);

            if (diffObj.contains(QStringLiteral("+"))) {
                const QJsonObject plus = diffObj.value(QStringLiteral("+")).toObject();
                if (plus.contains(QStringLiteral("s"))) {
                    st.state = plus.value(QStringLiteral("s")).toVariant().toString();
                }
                if (plus.contains(QStringLiteral("a"))) {
                    const QJsonObject addedAttrs = plus.value(QStringLiteral("a")).toObject();
                    for (auto attrIt = addedAttrs.constBegin(); attrIt != addedAttrs.constEnd(); ++attrIt) {
                        st.attributes.insert(attrIt.key(), attrIt.value());
                    }
                }
                if (plus.contains(QStringLiteral("lu"))) {
                    const QDateTime ts = parseHaTimestamp(plus.value(QStringLiteral("lu")));
                    if (ts.isValid()) {
                        st.lastUpdated = ts;
                    }
                } else if (plus.contains(QStringLiteral("lc"))) {
                    const QDateTime ts = parseHaTimestamp(plus.value(QStringLiteral("lc")));
                    if (ts.isValid()) {
                        st.lastUpdated = ts;
                    }
                }
            }

            if (diffObj.contains(QStringLiteral("-"))) {
                const QJsonObject minus = diffObj.value(QStringLiteral("-")).toObject();
                const QJsonArray removedAttrs = minus.value(QStringLiteral("a")).toArray();
                for (const QJsonValue &keyVal : removedAttrs) {
                    st.attributes.remove(keyVal.toString());
                }
            }

            if (!st.lastUpdated.isValid()) {
                st.lastUpdated = QDateTime::currentDateTime();
            }

            m_states.insert(entityId, st);
            Q_EMIT entityStateUpdated(entityId, st.state, st.attributes, st.lastUpdated);
        }
    }
}

void HAWebSocketClient::setConnectionState(bool connected, const QString &status)
{
    if (m_connected == connected && m_statusText == status) {
        return;
    }
    m_connected = connected;
    m_statusText = status;
    Q_EMIT connectionStateChanged();
}

QDateTime HAWebSocketClient::parseHaTimestamp(const QJsonValue &val)
{
    if (val.isDouble()) {
        const double secs = val.toDouble();
        if (secs > 0.0) {
            return QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(secs * 1000.0));
        }
    } else if (val.isString()) {
        const QDateTime dt = QDateTime::fromString(val.toString(), Qt::ISODate);
        if (dt.isValid()) {
            return dt.toLocalTime();
        }
    }
    return {};
}

} // namespace catchypills::ha
