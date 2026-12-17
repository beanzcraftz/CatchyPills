#include "IoTController.hpp"

#include "app/ConfigManager.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QUrl>

namespace catchypills::iot {

namespace {
constexpr const char *kKnownDeviceIds[] = {
    "office_ac",
    "office_fan",
    "office_outlet",
    "office_lamp",
    "shed_ac",
    "shed_fan",
    "shed_outlet",
    "shed_lights",
    "air_compressor",
    "all_off",
};

QString normalizeEnvSuffix(const QString &deviceId)
{
    QString out;
    out.reserve(deviceId.size());
    for (const QChar ch : deviceId.trimmed()) {
        if (ch.isLetterOrNumber()) {
            out.append(ch.toUpper());
        } else if (!out.endsWith(QLatin1Char('_'))) {
            out.append(QLatin1Char('_'));
        }
    }
    return out;
}

QString haServiceForDomain(const QString &domain)
{
    if (domain == QLatin1String("scene") || domain == QLatin1String("script")) {
        return QStringLiteral("turn_on");
    }
    if (domain == QLatin1String("button") || domain == QLatin1String("input_button")) {
        return QStringLiteral("press");
    }
    return QStringLiteral("toggle");
}

QString stripTrailingApiSuffix(QString url)
{
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    for (const char *suffix : {"/api/webhook", "/api/services", "/api"}) {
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

IoTController::IoTController(const app::ConfigManager *config, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_nam(new QNetworkAccessManager(this))
{
    m_statusText = isConfigured()
        ? QStringLiteral("Ready to trigger smart devices")
        : QStringLiteral("Set Home Assistant URL in Settings or ~/.config/catchypills/.env");
}

void IoTController::reloadConfig()
{
    m_statusText = isConfigured()
        ? QStringLiteral("Ready to trigger smart devices")
        : QStringLiteral("Set Home Assistant URL in Settings or ~/.config/catchypills/.env");
    Q_EMIT stateChanged();
}

bool IoTController::isConfigured() const
{
    if (!m_config) {
        return false;
    }
    if (!resolveHaBaseUrl().isEmpty()) {
        return true;
    }
    for (const char *id : kKnownDeviceIds) {
        const QString suffix = normalizeEnvSuffix(QString::fromLatin1(id));
        if (!m_config->envValue(QStringLiteral("IOT_WEBHOOK_") + suffix).trimmed().isEmpty()
            || !m_config->envValue(QStringLiteral("IOT_ENTITY_") + suffix).trimmed().isEmpty()) {
            return true;
        }
    }
    return false;
}

QString IoTController::resolveHaBaseUrl() const
{
    if (!m_config) {
        return {};
    }
    QString base = m_config->envValue(QStringLiteral("IOT_HA_URL")).trimmed();
    if (base.isEmpty()) {
        base = m_config->envValue(QStringLiteral("IOT_WEBHOOK_BASE")).trimmed();
    }
    return stripTrailingApiSuffix(base);
}

QString IoTController::resolveEntityId(const QString &deviceId) const
{
    if (!m_config) {
        return {};
    }
    const QString primaryKey = QStringLiteral("IOT_ENTITY_") + normalizeEnvSuffix(deviceId);
    const QString val = m_config->envValue(primaryKey).trimmed();
    if (!val.isEmpty()) {
        return val;
    }

    // Friendly fallbacks for office / shed aliases
    QStringList fallbacks;
    if (deviceId == QLatin1String("office_ac")) {
        fallbacks << QStringLiteral("IOT_ENTITY_SHED_AC") << QStringLiteral("IOT_ENTITY_GREE_AC");
    } else if (deviceId == QLatin1String("office_fan")) {
        fallbacks << QStringLiteral("IOT_ENTITY_ARLEC_FAN") << QStringLiteral("IOT_ENTITY_SHED_FAN");
    } else if (deviceId == QLatin1String("office_outlet")) {
        fallbacks << QStringLiteral("IOT_ENTITY_POWER_OUTLET") << QStringLiteral("IOT_ENTITY_SHED_OUTLET");
    } else if (deviceId == QLatin1String("office_lamp")) {
        fallbacks << QStringLiteral("IOT_ENTITY_LAMP") << QStringLiteral("IOT_ENTITY_OFFICE_LIGHTS")
                  << QStringLiteral("IOT_ENTITY_SHED_LIGHTS");
    }

    for (const QString &alt : fallbacks) {
        const QString altVal = m_config->envValue(alt).trimmed();
        if (!altVal.isEmpty()) {
            return altVal;
        }
    }

    return {};
}

QString IoTController::resolveWebhookUrl(const QString &deviceId) const
{
    if (!m_config) {
        return {};
    }

    const QString specificKey = QStringLiteral("IOT_WEBHOOK_") + normalizeEnvSuffix(deviceId);
    const QString specificUrl = m_config->envValue(specificKey).trimmed();
    if (!specificUrl.isEmpty()) {
        return specificUrl;
    }

    const QString base = m_config->envValue(QStringLiteral("IOT_WEBHOOK_BASE")).trimmed();
    if (base.isEmpty()) {
        return {};
    }

    const QString encodedId = QString::fromLatin1(QUrl::toPercentEncoding(deviceId));
    if (base.contains(QStringLiteral("{device}"))) {
        QString replaced = base;
        replaced.replace(QStringLiteral("{device}"), encodedId);
        return replaced;
    }
    if (base.contains(QStringLiteral("%1"))) {
        return base.arg(encodedId);
    }
    if (base.endsWith(QLatin1Char('='))) {
        return base + encodedId;
    }
    if (base.contains(QLatin1Char('?'))) {
        return base + QStringLiteral("&device=") + encodedId;
    }
    return (base.endsWith(QLatin1Char('/')) ? base : base + QLatin1Char('/')) + encodedId;
}

void IoTController::triggerDevice(const QString &deviceId)
{
    const QString cleanId = deviceId.trimmed();
    if (cleanId.isEmpty()) {
        return;
    }

    QUrl url;
    QJsonObject payload;
    QString entityId = resolveEntityId(cleanId);

    if (!entityId.isEmpty()) {
        if (!entityId.contains(QLatin1Char('.'))) {
            const QString defaultDomain = (cleanId.contains(QLatin1String("light")) || cleanId.contains(QLatin1String("lamp")))
                ? QStringLiteral("light")
                : (cleanId.contains(QLatin1String("ac")) || cleanId.contains(QLatin1String("climate")))
                    ? QStringLiteral("climate")
                    : (cleanId.contains(QLatin1String("all_off")) || cleanId.contains(QLatin1String("scene")))
                        ? QStringLiteral("scene")
                        : QStringLiteral("switch");
            entityId = QStringLiteral("%1.%2").arg(defaultDomain, entityId);
        }

        const int dotIdx = entityId.indexOf(QLatin1Char('.'));
        if (dotIdx <= 0 || dotIdx >= entityId.size() - 1) {
            m_statusText = QStringLiteral("Invalid HA entity '%1' (expected domain.name)").arg(entityId);
            Q_EMIT stateChanged();
            return;
        }
        const QString haBase = resolveHaBaseUrl();
        if (haBase.isEmpty()) {
            m_statusText = QStringLiteral("Set Home Assistant URL in Settings or .env");
            Q_EMIT stateChanged();
            return;
        }
        const QString domain = entityId.left(dotIdx).toLower();
        const QString service = haServiceForDomain(domain);
        url = QUrl(QStringLiteral("%1/api/services/%2/%3").arg(haBase, domain, service));
        payload = QJsonObject{{QStringLiteral("entity_id"), entityId}};
    } else {
        const QString specificWebhook = m_config
            ? m_config->envValue(QStringLiteral("IOT_WEBHOOK_") + normalizeEnvSuffix(cleanId)).trimmed()
            : QString();
        const QString base = m_config
            ? m_config->envValue(QStringLiteral("IOT_WEBHOOK_BASE")).trimmed()
            : QString();

        bool anyHaEntityConfigured = m_config && !m_config->envValue(QStringLiteral("IOT_HA_URL")).trimmed().isEmpty();
        if (!anyHaEntityConfigured && m_config) {
            for (const char *id : kKnownDeviceIds) {
                if (!resolveEntityId(QString::fromLatin1(id)).isEmpty()) {
                    anyHaEntityConfigured = true;
                    break;
                }
            }
        }

        if (specificWebhook.isEmpty() && anyHaEntityConfigured && !base.contains(QStringLiteral("webhook"), Qt::CaseInsensitive)) {
            m_statusText = QStringLiteral("Map IOT_ENTITY_%1 in Settings").arg(normalizeEnvSuffix(cleanId));
            Q_EMIT stateChanged();
            return;
        }

        const QString urlStr = resolveWebhookUrl(cleanId);
        url = QUrl(urlStr);
        if (urlStr.isEmpty() || !url.isValid()) {
            m_statusText = QStringLiteral("Set Home Assistant URL or entity in Settings");
            Q_EMIT stateChanged();
            return;
        }
        payload = QJsonObject{{QStringLiteral("deviceId"), cleanId},
                              {QStringLiteral("action"), QStringLiteral("toggle")}};
    }

    if (!url.isValid()) {
        m_statusText = QStringLiteral("Invalid Home Assistant / webhook URL");
        Q_EMIT stateChanged();
        return;
    }

    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    if (m_config) {
        QString token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (token.isEmpty()) {
            token = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (!token.isEmpty()) {
            request.setRawHeader("Authorization",
                                 QStringLiteral("Bearer %1").arg(token).toUtf8());
        }
    }

    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    ++m_pendingRequests;
    m_statusText = QStringLiteral("Sending %1 command...").arg(cleanId);
    Q_EMIT stateChanged();

    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cleanId]() {
        onReplyFinished(reply, cleanId);
    });
}

void IoTController::onReplyFinished(QNetworkReply *reply, const QString &deviceId)
{
    reply->deleteLater();
    m_pendingRequests = qMax(0, m_pendingRequests - 1);

    const int statusCode =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError
        || (statusCode != 0 && (statusCode < 200 || statusCode >= 300))) {
        const QString detail = statusCode > 0
            ? QStringLiteral("HTTP %1: %2").arg(statusCode).arg(reply->errorString())
            : reply->errorString();
        m_statusText = QStringLiteral("Failed (%1): %2").arg(deviceId, detail);
        qWarning("IoTController: request error for %s (%s): %s",
                 qPrintable(deviceId),
                 qPrintable(reply->url().toString()),
                 qPrintable(detail));
        Q_EMIT stateChanged();
        return;
    }

    m_lastTriggeredDevice = deviceId;
    m_statusText = QStringLiteral("Toggled %1").arg(deviceId);
    Q_EMIT stateChanged();

    QProcess::startDetached(
        QStringLiteral("notify-send"),
        {QStringLiteral("-a"),
         QStringLiteral("CatchyPills IoT"),
         QStringLiteral("IoT Trigger Sent"),
         QStringLiteral("Toggled device: %1").arg(deviceId)});
}

void IoTController::setClimateMode(const QString &entityId, const QString &mode)
{
    QString target = entityId.trimmed();
    if (target.isEmpty()) {
        target = QStringLiteral("office_ac");
    }
    if (!target.contains(QLatin1Char('.'))) {
        const QString resolved = resolveEntityId(target);
        target = !resolved.isEmpty() ? resolved : QStringLiteral("climate.%1").arg(target);
    } else if (target == QLatin1String("climate.gree_ac")) {
        const QString envMapped = resolveEntityId(QStringLiteral("office_ac"));
        if (!envMapped.isEmpty()) {
            target = envMapped;
        }
    }

    const QString haBase = resolveHaBaseUrl();
    if (haBase.isEmpty()) {
        m_statusText = QStringLiteral("Set Home Assistant URL in Settings or .env");
        Q_EMIT stateChanged();
        return;
    }

    const QUrl url(QStringLiteral("%1/api/services/climate/set_hvac_mode").arg(haBase));
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    if (m_config) {
        QString token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (token.isEmpty()) {
            token = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (!token.isEmpty()) {
            request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(token).toUtf8());
        }
    }

    const QJsonObject payload{
        {QStringLiteral("entity_id"), target},
        {QStringLiteral("hvac_mode"), mode.trimmed().toLower()}
    };
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    ++m_pendingRequests;
    m_statusText = QStringLiteral("Setting AC to %1...").arg(mode);
    Q_EMIT stateChanged();

    const QString targetForLog = target;
    const QString modeForLog = mode;
    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, targetForLog, modeForLog]() {
        reply->deleteLater();
        m_pendingRequests = qMax(0, m_pendingRequests - 1);
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (reply->error() != QNetworkReply::NoError
            || (statusCode != 0 && (statusCode < 200 || statusCode >= 300))) {
            const QString detail = statusCode > 0
                ? QStringLiteral("HTTP %1: %2").arg(statusCode).arg(reply->errorString())
                : reply->errorString();
            m_statusText = QStringLiteral("Failed mode (%1): %2").arg(modeForLog, detail);
            Q_EMIT stateChanged();
            return;
        }

        m_lastTriggeredDevice = targetForLog;
        m_statusText = QStringLiteral("AC Mode: %1").arg(modeForLog);
        Q_EMIT stateChanged();

        QProcess::startDetached(
            QStringLiteral("notify-send"),
            {QStringLiteral("-a"),
             QStringLiteral("CatchyPills IoT"),
             QStringLiteral("AC Mode Updated"),
             QStringLiteral("%1 set to %2").arg(targetForLog, modeForLog)});
    });
}

void IoTController::setClimateTemperature(const QString &entityId, double temperature)
{
    QString target = entityId.trimmed();
    if (target.isEmpty()) {
        target = QStringLiteral("office_ac");
    }
    if (!target.contains(QLatin1Char('.'))) {
        const QString resolved = resolveEntityId(target);
        target = !resolved.isEmpty() ? resolved : QStringLiteral("climate.%1").arg(target);
    } else if (target == QLatin1String("climate.gree_ac")) {
        const QString envMapped = resolveEntityId(QStringLiteral("office_ac"));
        if (!envMapped.isEmpty()) {
            target = envMapped;
        }
    }

    const QString haBase = resolveHaBaseUrl();
    if (haBase.isEmpty()) {
        m_statusText = QStringLiteral("Set Home Assistant URL in Settings or .env");
        Q_EMIT stateChanged();
        return;
    }

    const QUrl url(QStringLiteral("%1/api/services/climate/set_temperature").arg(haBase));
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    if (m_config) {
        QString token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (token.isEmpty()) {
            token = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (!token.isEmpty()) {
            request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(token).toUtf8());
        }
    }

    const QJsonObject payload{
        {QStringLiteral("entity_id"), target},
        {QStringLiteral("temperature"), temperature}
    };
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    ++m_pendingRequests;
    m_statusText = QStringLiteral("Setting temp to %1°C...").arg(QString::number(temperature, 'f', 1));
    Q_EMIT stateChanged();

    const QString targetForLog = target;
    const double tempForLog = temperature;
    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, targetForLog, tempForLog]() {
        reply->deleteLater();
        m_pendingRequests = qMax(0, m_pendingRequests - 1);
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (reply->error() != QNetworkReply::NoError
            || (statusCode != 0 && (statusCode < 200 || statusCode >= 300))) {
            const QString detail = statusCode > 0
                ? QStringLiteral("HTTP %1: %2").arg(statusCode).arg(reply->errorString())
                : reply->errorString();
            m_statusText = QStringLiteral("Failed temp: %1").arg(detail);
            Q_EMIT stateChanged();
            return;
        }

        m_lastTriggeredDevice = targetForLog;
        m_statusText = QStringLiteral("AC Temp: %1°C").arg(QString::number(tempForLog, 'f', 1));
        Q_EMIT stateChanged();

        QProcess::startDetached(
            QStringLiteral("notify-send"),
            {QStringLiteral("-a"),
             QStringLiteral("CatchyPills IoT"),
             QStringLiteral("AC Temperature Updated"),
             QStringLiteral("%1 set to %2°C").arg(targetForLog, QString::number(tempForLog, 'f', 1))});
    });
}

void IoTController::setClimateFanMode(const QString &entityId, const QString &fanMode)
{
    QString target = entityId.trimmed();
    if (target.isEmpty()) {
        target = QStringLiteral("office_ac");
    }
    if (!target.contains(QLatin1Char('.'))) {
        const QString resolved = resolveEntityId(target);
        target = !resolved.isEmpty() ? resolved : QStringLiteral("climate.%1").arg(target);
    } else if (target == QLatin1String("climate.gree_ac")) {
        const QString envMapped = resolveEntityId(QStringLiteral("office_ac"));
        if (!envMapped.isEmpty()) {
            target = envMapped;
        }
    }

    const QString haBase = resolveHaBaseUrl();
    if (haBase.isEmpty()) {
        m_statusText = QStringLiteral("Set Home Assistant URL in Settings or .env");
        Q_EMIT stateChanged();
        return;
    }

    const QUrl url(QStringLiteral("%1/api/services/climate/set_fan_mode").arg(haBase));
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    if (m_config) {
        QString token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (token.isEmpty()) {
            token = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (!token.isEmpty()) {
            request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(token).toUtf8());
        }
    }

    const QJsonObject payload{
        {QStringLiteral("entity_id"), target},
        {QStringLiteral("fan_mode"), fanMode.trimmed().toLower()}
    };
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    ++m_pendingRequests;
    m_statusText = QStringLiteral("Setting AC fan to %1...").arg(fanMode);
    Q_EMIT stateChanged();

    const QString targetForLog = target;
    const QString fanModeForLog = fanMode;
    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, targetForLog, fanModeForLog]() {
        reply->deleteLater();
        m_pendingRequests = qMax(0, m_pendingRequests - 1);
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (reply->error() != QNetworkReply::NoError
            || (statusCode != 0 && (statusCode < 200 || statusCode >= 300))) {
            const QString detail = statusCode > 0
                ? QStringLiteral("HTTP %1: %2").arg(statusCode).arg(reply->errorString())
                : reply->errorString();
            m_statusText = QStringLiteral("Failed fan (%1): %2").arg(fanModeForLog, detail);
            Q_EMIT stateChanged();
            return;
        }

        m_lastTriggeredDevice = targetForLog;
        m_statusText = QStringLiteral("AC Fan: %1").arg(fanModeForLog);
        Q_EMIT stateChanged();

        QProcess::startDetached(
            QStringLiteral("notify-send"),
            {QStringLiteral("-a"),
             QStringLiteral("CatchyPills IoT"),
             QStringLiteral("AC Fan Mode Updated"),
             QStringLiteral("%1 fan set to %2").arg(targetForLog, fanModeForLog)});
    });
}

void IoTController::toggleBluettiAc(bool state)
{
    const QString haBase = resolveHaBaseUrl();
    if (haBase.isEmpty()) {
        m_statusText = QStringLiteral("Set Home Assistant URL in Settings or .env");
        Q_EMIT stateChanged();
        return;
    }

    const QString service = state ? QStringLiteral("turn_on") : QStringLiteral("turn_off");
    const QUrl url(QStringLiteral("%1/api/services/switch/%2").arg(haBase, service));
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    if (m_config) {
        QString token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (token.isEmpty()) {
            token = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (!token.isEmpty()) {
            request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(token).toUtf8());
        }
    }

    const QJsonObject payload{{QStringLiteral("entity_id"), QStringLiteral("switch.ac200_ac_output")}};
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    m_bluettiAcOn = state;
    Q_EMIT bluettiSwitchesUpdated();

    ++m_pendingRequests;
    m_statusText = QStringLiteral("Turning Bluetti AC Inverter %1...").arg(state ? QStringLiteral("ON") : QStringLiteral("OFF"));
    Q_EMIT stateChanged();

    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, state]() {
        reply->deleteLater();
        m_pendingRequests = qMax(0, m_pendingRequests - 1);
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (reply->error() != QNetworkReply::NoError
            || (statusCode != 0 && (statusCode < 200 || statusCode >= 300))) {
            const QString detail = statusCode > 0
                ? QStringLiteral("HTTP %1: %2").arg(statusCode).arg(reply->errorString())
                : reply->errorString();
            m_statusText = QStringLiteral("Failed Bluetti AC: %1").arg(detail);
            m_bluettiAcOn = !state;
            Q_EMIT bluettiSwitchesUpdated();
            Q_EMIT stateChanged();
            return;
        }

        m_lastTriggeredDevice = QStringLiteral("switch.ac200_ac_output");
        m_statusText = QStringLiteral("Bluetti AC Inverter: %1").arg(state ? QStringLiteral("ON") : QStringLiteral("OFF"));
        Q_EMIT stateChanged();

        QProcess::startDetached(
            QStringLiteral("notify-send"),
            {QStringLiteral("-a"),
             QStringLiteral("CatchyPills IoT"),
             QStringLiteral("Bluetti Inverter"),
             QStringLiteral("AC Inverter turned %1").arg(state ? QStringLiteral("ON") : QStringLiteral("OFF"))});
    });
}

void IoTController::toggleBluettiDc(bool state)
{
    const QString haBase = resolveHaBaseUrl();
    if (haBase.isEmpty()) {
        m_statusText = QStringLiteral("Set Home Assistant URL in Settings or .env");
        Q_EMIT stateChanged();
        return;
    }

    const QString service = state ? QStringLiteral("turn_on") : QStringLiteral("turn_off");
    const QUrl url(QStringLiteral("%1/api/services/switch/%2").arg(haBase, service));
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    if (m_config) {
        QString token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        if (token.isEmpty()) {
            token = m_config->envValue(QStringLiteral("IOT_WEBHOOK_TOKEN")).trimmed();
        }
        if (!token.isEmpty()) {
            request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(token).toUtf8());
        }
    }

    const QJsonObject payload{{QStringLiteral("entity_id"), QStringLiteral("switch.ac200_dc_output")}};
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    m_bluettiDcOn = state;
    Q_EMIT bluettiSwitchesUpdated();

    ++m_pendingRequests;
    m_statusText = QStringLiteral("Turning Bluetti DC Inverter %1...").arg(state ? QStringLiteral("ON") : QStringLiteral("OFF"));
    Q_EMIT stateChanged();

    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, state]() {
        reply->deleteLater();
        m_pendingRequests = qMax(0, m_pendingRequests - 1);
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (reply->error() != QNetworkReply::NoError
            || (statusCode != 0 && (statusCode < 200 || statusCode >= 300))) {
            const QString detail = statusCode > 0
                ? QStringLiteral("HTTP %1: %2").arg(statusCode).arg(reply->errorString())
                : reply->errorString();
            m_statusText = QStringLiteral("Failed Bluetti DC: %1").arg(detail);
            m_bluettiDcOn = !state;
            Q_EMIT bluettiSwitchesUpdated();
            Q_EMIT stateChanged();
            return;
        }

        m_lastTriggeredDevice = QStringLiteral("switch.ac200_dc_output");
        m_statusText = QStringLiteral("Bluetti DC Inverter: %1").arg(state ? QStringLiteral("ON") : QStringLiteral("OFF"));
        Q_EMIT stateChanged();

        QProcess::startDetached(
            QStringLiteral("notify-send"),
            {QStringLiteral("-a"),
             QStringLiteral("CatchyPills IoT"),
             QStringLiteral("Bluetti Inverter"),
             QStringLiteral("DC Inverter turned %1").arg(state ? QStringLiteral("ON") : QStringLiteral("OFF"))});
    });
}

void IoTController::handleEntityUpdate(const QString &entityId,
                                       const QString &state,
                                       const QJsonObject &attributes,
                                       const QDateTime &lastUpdated)
{
    Q_UNUSED(lastUpdated);

    if (entityId == QLatin1String("switch.ac200_ac_output")) {
        const bool isOn = (state == QLatin1String("on"));
        if (m_bluettiAcOn != isOn) {
            m_bluettiAcOn = isOn;
            Q_EMIT bluettiSwitchesUpdated();
        }
        return;
    }

    if (entityId == QLatin1String("switch.ac200_dc_output")) {
        const bool isOn = (state == QLatin1String("on"));
        if (m_bluettiDcOn != isOn) {
            m_bluettiDcOn = isOn;
            Q_EMIT bluettiSwitchesUpdated();
        }
        return;
    }

    Q_EMIT entityStateChanged(entityId, state, attributes);
}

} // namespace catchypills::iot
