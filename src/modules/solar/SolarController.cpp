#include "SolarController.hpp"

#include "app/ConfigManager.hpp"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QTime>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace catchypills::solar {

namespace {

double parseJsonDouble(const QJsonValue &val, double defaultVal = 0.0)
{
    if (val.isDouble()) {
        return val.toDouble();
    }
    if (val.isString()) {
        bool ok = false;
        const double parsed = val.toString().trimmed().toDouble(&ok);
        if (ok) {
            return parsed;
        }
    }
    return defaultVal;
}

QString stripTrailingApiSuffix(QString url)
{
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    for (const char *suffix : {"/api/webhook", "/api/services", "/api/template", "/api"}) {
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

SolarController::SolarController(const app::ConfigManager *config, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_nam(new QNetworkAccessManager(this))
    , m_pollTimer(new QTimer(this))
    , m_staleTimer(new QTimer(this))
{
    int intervalMs = kDefaultPollIntervalMs;
    if (m_config) {
        bool ok = false;
        const int customMs = m_config->envValue(QStringLiteral("SOLAR_POLL_INTERVAL_MS")).toInt(&ok);
        if (ok && customMs > 0) {
            intervalMs = std::clamp(customMs, 2000, 300000);
        }
    }

    m_pollTimer->setInterval(intervalMs);
    connect(m_pollTimer, &QTimer::timeout, this, &SolarController::refresh);

    m_staleTimer->setInterval(60000);
    connect(m_staleTimer, &QTimer::timeout, this, &SolarController::updateStaleStates);
    m_staleTimer->start();
}

void SolarController::setWebSocketManaged(bool managed)
{
    m_wsManaged = managed;
    if (m_wsManaged) {
        m_pollTimer->stop();
    } else if (m_enabled && isConfigured() && !m_pollTimer->isActive()) {
        m_pollTimer->start();
    }
}

void SolarController::reloadConfig()
{
    int intervalMs = kDefaultPollIntervalMs;
    if (m_config) {
        bool ok = false;
        const int customMs = m_config->envValue(QStringLiteral("SOLAR_POLL_INTERVAL_MS")).toInt(&ok);
        if (ok && customMs > 0) {
            intervalMs = std::clamp(customMs, 2000, 300000);
        }
    }
    m_pollTimer->setInterval(intervalMs);

    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply = nullptr;
    }
    if (m_batteryReply) {
        m_batteryReply->abort();
        m_batteryReply = nullptr;
    }
    m_fetchInFlight = false;

    if (!isConfigured()) {
        m_pollTimer->stop();
        m_available = false;
        m_generationKw = 0.0;
        m_consumptionKw = 0.0;
        m_dailyGenerationKwh = 0.0;
        m_dailyConsumptionKwh = 0.0;
        m_generationText = QStringLiteral("-- kW");
        m_consumptionText = QStringLiteral("-- kW");
        m_dailyGenerationText.clear();
        m_dailyConsumptionText.clear();
        m_netText = QStringLiteral("0.0 kW");
        m_lastUpdatedText.clear();
        m_bluettiInputPowerText = QStringLiteral("In: 0W");
        m_bluettiOutputPowerText = QStringLiteral("Out: 0W");
        m_bluettiInputWatts = 0.0;
        m_bluettiOutputWatts = 0.0;
        m_tomorrowPeakTime = QStringLiteral("--");
        m_tomorrowSolarKwh = QStringLiteral("--");
        Q_EMIT telemetryUpdated();
        return;
    }

    Q_EMIT telemetryUpdated();
    if (m_enabled && !m_wsManaged) {
        refresh();
        if (!m_pollTimer->isActive()) {
            m_pollTimer->start();
        }
    }
}

QString SolarController::endpointUrl() const
{
    if (!m_config) {
        return {};
    }
    return m_config->envValue(QStringLiteral("SOLAR_API_URL")).trimmed();
}

QString SolarController::resolveHaBaseUrl() const
{
    if (!m_config) {
        return {};
    }
    QString base = m_config->envValue(QStringLiteral("SOLAR_API_URL")).trimmed();
    if (base.isEmpty() || !base.startsWith(QLatin1String("http"), Qt::CaseInsensitive)
        || base.contains(QLatin1String(":8123"))) {
        QString haBase = m_config->envValue(QStringLiteral("IOT_HA_URL")).trimmed();
        if (haBase.isEmpty()) {
            haBase = m_config->envValue(QStringLiteral("IOT_WEBHOOK_BASE")).trimmed();
        }
        if (!haBase.isEmpty()) {
            base = haBase;
        }
    }
    return stripTrailingApiSuffix(base);
}

QString SolarController::resolveApiKey() const
{
    if (!m_config) {
        return {};
    }
    QString key = m_config->envValue(QStringLiteral("SOLAR_API_KEY")).trimmed();
    if (key.isEmpty()) {
        key = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
    }
    return key;
}

bool SolarController::isConfigured() const
{
    if (!m_config) {
        return false;
    }
    if (!m_config->envValue(QStringLiteral("SOLAR_GEN_ENTITY")).trimmed().isEmpty()) {
        return true;
    }
    const QString url = endpointUrl();
    if (!url.isEmpty()) {
        return true;
    }
    return false;
}

void SolarController::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;

    if (!m_enabled) {
        m_pollTimer->stop();
        if (m_activeReply) {
            m_activeReply->abort();
            m_activeReply = nullptr;
        }
        if (m_batteryReply) {
            m_batteryReply->abort();
            m_batteryReply = nullptr;
        }
        m_fetchInFlight = false;
        return;
    }

    if (isConfigured()) {
        refresh();
        m_pollTimer->start();
    } else {
        Q_EMIT telemetryUpdated();
    }
}

void SolarController::refresh()
{
    if (!m_enabled || !m_config) {
        return;
    }

    fetchBatteryTelemetry();

    if (m_fetchInFlight) {
        return;
    }

    const QString customApiUrl = endpointUrl();
    const QString genEntity = m_config->envValue(QStringLiteral("SOLAR_GEN_ENTITY")).trimmed();
    const QString loadEntity = m_config->envValue(QStringLiteral("SOLAR_LOAD_ENTITY")).trimmed();
    const QString dailyGenEntity = m_config->envValue(QStringLiteral("SOLAR_DAILY_GEN_ENTITY")).trimmed();
    const QString dailyLoadEntity = m_config->envValue(QStringLiteral("SOLAR_DAILY_LOAD_ENTITY")).trimmed();

    const bool isHaMode = !genEntity.isEmpty()
        || customApiUrl.contains(QLatin1String("/api/template"), Qt::CaseInsensitive)
        || (!customApiUrl.isEmpty() && customApiUrl.contains(QLatin1String(":8123")));

    if (isHaMode) {
        const QString haBase = resolveHaBaseUrl();
        if (haBase.isEmpty()) {
            Q_EMIT telemetryUpdated();
            return;
        }

        const QUrl url(haBase + QStringLiteral("/api/template"));
        if (!url.isValid()) {
            Q_EMIT telemetryUpdated();
            return;
        }

        m_fetchInFlight = true;

        QNetworkRequest request(url);
        request.setTransferTimeout(8000);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

        const QString apiKey = resolveApiKey();
        if (!apiKey.isEmpty()) {
            request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(apiKey).toUtf8());
        }

        const QString activeGen = !genEntity.isEmpty() ? genEntity : QStringLiteral("sensor.beans_residence_plant_power");
        const QString activeLoad = !loadEntity.isEmpty() ? loadEntity : QStringLiteral("sensor.beans_residence_sensor_83128");
        const QString activeDailyGen = !dailyGenEntity.isEmpty() ? dailyGenEntity : QStringLiteral("sensor.beans_residence_daily_yield_of_plant");
        const QString activeDailyLoad = !dailyLoadEntity.isEmpty() ? dailyLoadEntity : QStringLiteral("sensor.beans_residence_daily_load_consumption");

        const QString tmpl = QStringLiteral(
            "{\"current_generation_kw\": {{ (states('%1') | float(0) / (1000 if state_attr('%1', 'unit_of_measurement') == 'W' else 1)) | round(2) }}, "
            "\"household_consumption_kw\": {{ (states('%2') | float(0) / (1000 if state_attr('%2', 'unit_of_measurement') == 'W' else 1)) | round(2) }}, "
            "\"daily_generation_kwh\": {{ (states('%3') | float(0) / (1000 if state_attr('%3', 'unit_of_measurement') == 'Wh' else 1)) | round(1) }}, "
            "\"daily_consumption_kwh\": {{ (states('%4') | float(0) / (1000 if state_attr('%4', 'unit_of_measurement') == 'Wh' else 1)) | round(1) }}, "
            "\"grid_export_power_kw\": {{ (states('sensor.grid_export_power') | float(0) / (1000 if state_attr('sensor.grid_export_power', 'unit_of_measurement') == 'W' else 1)) | round(2) }}, "
            "\"tomorrow_peak_time\": \"{{ states('sensor.power_highest_peak_time_tomorrow') }}\", "
            "\"tomorrow_energy_kwh\": \"{{ states('sensor.energy_production_tomorrow') }}\"}"
        ).arg(activeGen, activeLoad, activeDailyGen, activeDailyLoad);

        QJsonObject bodyObj;
        bodyObj.insert(QStringLiteral("template"), tmpl);
        const QByteArray bodyData = QJsonDocument(bodyObj).toJson(QJsonDocument::Compact);

        QNetworkReply *reply = m_nam->post(request, bodyData);
        m_activeReply = reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            onReplyFinished(reply);
        });
        return;
    }

    const QUrl url(customApiUrl);
    if (customApiUrl.isEmpty() || !url.isValid()) {
        Q_EMIT telemetryUpdated();
        return;
    }

    m_fetchInFlight = true;

    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));

    const QString apiKey = resolveApiKey();
    if (!apiKey.isEmpty()) {
        request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(apiKey).toUtf8());
    }

    QNetworkReply *reply = m_nam->get(request);
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onReplyFinished(reply);
    });
}

void SolarController::onReplyFinished(QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_activeReply != reply) {
        m_fetchInFlight = false;
        return;
    }
    m_activeReply = nullptr;
    m_fetchInFlight = false;

    if (reply->error() != QNetworkReply::NoError) {
        qWarning("SolarController: telemetry fetch failed: %s", qPrintable(reply->errorString()));
        return;
    }

    const QByteArray rawData = reply->readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(rawData);
    if (!doc.isObject()) {
        qWarning("SolarController: response is not a valid JSON object: %s", qPrintable(QString::fromUtf8(rawData).left(200)));
        return;
    }

    QJsonObject obj = doc.object();
    if (!obj.contains(QStringLiteral("current_generation_kw"))
        && obj.value(QStringLiteral("data")).isObject()) {
        obj = obj.value(QStringLiteral("data")).toObject();
    }

    if (!obj.contains(QStringLiteral("current_generation_kw"))
        || !obj.contains(QStringLiteral("household_consumption_kw"))) {
        return;
    }

    m_generationKw = parseJsonDouble(obj.value(QStringLiteral("current_generation_kw")));
    m_consumptionKw = parseJsonDouble(obj.value(QStringLiteral("household_consumption_kw")));
    m_dailyGenerationKwh = parseJsonDouble(obj.value(QStringLiteral("daily_generation_kwh")));
    m_dailyConsumptionKwh = parseJsonDouble(obj.value(QStringLiteral("daily_consumption_kwh")));

    m_generationText = QStringLiteral("%1 kW").arg(QString::number(m_generationKw, 'f', 1));
    m_consumptionText = QStringLiteral("%1 kW").arg(QString::number(m_consumptionKw, 'f', 1));

    if (m_dailyGenerationKwh > 0.0 || obj.contains(QStringLiteral("daily_generation_kwh"))) {
        m_dailyGenerationText = QStringLiteral("%1 kWh").arg(QString::number(m_dailyGenerationKwh, 'f', 1));
    } else {
        m_dailyGenerationText.clear();
    }

    if (m_dailyConsumptionKwh > 0.0 || obj.contains(QStringLiteral("daily_consumption_kwh"))) {
        m_dailyConsumptionText = QStringLiteral("%1 kWh").arg(QString::number(m_dailyConsumptionKwh, 'f', 1));
    } else {
        m_dailyConsumptionText.clear();
    }

    const double diff = m_generationKw - m_consumptionKw;
    if (diff >= 0.05) {
        m_netText = QStringLiteral("+%1 kW").arg(QString::number(diff, 'f', 1));
    } else if (diff <= -0.05) {
        m_netText = QStringLiteral("%1 kW").arg(QString::number(std::abs(diff), 'f', 1));
    } else {
        m_netText = QStringLiteral("0.0 kW");
    }

    double exportKw = 0.0;
    if (obj.contains(QStringLiteral("grid_export_power_kw"))
        && obj.value(QStringLiteral("grid_export_power_kw")).toDouble(0.0) > 0.0) {
        exportKw = parseJsonDouble(obj.value(QStringLiteral("grid_export_power_kw")));
    } else {
        exportKw = std::max(0.0, diff);
    }

    if (exportKw > 4.0 && !m_hasNotifiedPeakSolar) {
        m_hasNotifiedPeakSolar = true;
        QProcess::startDetached(QStringLiteral("notify-send"),
            QStringList() << QStringLiteral("-u") << QStringLiteral("normal")
                          << QStringLiteral("-a") << QStringLiteral("CatchyPills")
                          << QStringLiteral("Peak Solar Active")
                          << QStringLiteral("Exporting > 4kW. Good time to run heavy appliances."));
    } else if (exportKw < 2.0) {
        m_hasNotifiedPeakSolar = false;
    }

    if (obj.contains(QStringLiteral("tomorrow_peak_time"))) {
        const QJsonValue peakVal = obj.value(QStringLiteral("tomorrow_peak_time"));
        const QString rawState = peakVal.isString() ? peakVal.toString().trimmed() : QString();
        if (rawState.isEmpty() || rawState == QLatin1String("unknown") || rawState == QLatin1String("unavailable")) {
            m_tomorrowPeakTime = QStringLiteral("--");
        } else {
            const QDateTime dt = QDateTime::fromString(rawState, Qt::ISODate);
            if (dt.isValid()) {
                m_tomorrowPeakTime = dt.toLocalTime().toString(QStringLiteral("h:mm AP"));
            } else {
                m_tomorrowPeakTime = QStringLiteral("--");
            }
        }
    }

    if (obj.contains(QStringLiteral("tomorrow_energy_kwh"))) {
        const QJsonValue energyVal = obj.value(QStringLiteral("tomorrow_energy_kwh"));
        if (energyVal.isDouble()) {
            m_tomorrowSolarKwh = QStringLiteral("%1 kWh").arg(QString::number(energyVal.toDouble(), 'f', 1));
        } else if (energyVal.isString()) {
            const QString rawEnergy = energyVal.toString().trimmed();
            bool ok = false;
            const double val = rawEnergy.toDouble(&ok);
            if (ok && rawEnergy != QLatin1String("unknown") && rawEnergy != QLatin1String("unavailable")) {
                m_tomorrowSolarKwh = QStringLiteral("%1 kWh").arg(QString::number(val, 'f', 1));
            } else {
                m_tomorrowSolarKwh = QStringLiteral("--");
            }
        } else {
            m_tomorrowSolarKwh = QStringLiteral("--");
        }
    }

    m_available = true;
    m_lastUpdatedText = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));

    Q_EMIT telemetryUpdated();
}

void SolarController::fetchBatteryTelemetry()
{
    if (m_batteryReply) {
        return;
    }
    QString haBase = resolveHaBaseUrl();
    if (haBase.isEmpty()) {
        haBase = QStringLiteral("http://192.168.1.244:8123");
    }

    const QUrl url(QStringLiteral("%1/api/template").arg(haBase));
    if (!url.isValid()) {
        return;
    }

    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CatchyPills/1.1"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    const QString apiKey = resolveApiKey();
    if (!apiKey.isEmpty()) {
        request.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(apiKey).toUtf8());
    }

    const QString tmpl = QStringLiteral(
        "{\"battery\": {{ states('sensor.ac200_battery_level') | float(100) }}, "
        "\"input_power\": {{ states('sensor.ac200_total_input_power') | float(0) }}, "
        "\"output_power\": {{ states('sensor.ac200_total_output_power') | float(0) }}}"
    );

    QJsonObject bodyObj;
    bodyObj.insert(QStringLiteral("template"), tmpl);
    const QByteArray bodyData = QJsonDocument(bodyObj).toJson(QJsonDocument::Compact);

    QNetworkReply *reply = m_nam->post(request, bodyData);
    m_batteryReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onBatteryReplyFinished(reply);
    });
}

void SolarController::onBatteryReplyFinished(QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_batteryReply != reply) {
        return;
    }
    m_batteryReply = nullptr;

    if (reply->error() != QNetworkReply::NoError) {
        qWarning("SolarController: Bluetti telemetry fetch failed: %s", qPrintable(reply->errorString()));
        return;
    }

    const QByteArray rawData = reply->readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(rawData);
    if (!doc.isObject()) {
        return;
    }

    const QJsonObject obj = doc.object();
    if (obj.contains(QStringLiteral("battery"))) {
        m_batteryPercentage = static_cast<int>(std::round(parseJsonDouble(obj.value(QStringLiteral("battery")), 100.0)));
        m_hasBattery = true;
    } else if (obj.contains(QStringLiteral("state"))) {
        const QString stateStr = obj.value(QStringLiteral("state")).toString().trimmed();
        bool ok = false;
        const double val = stateStr.toDouble(&ok);
        if (ok) {
            m_batteryPercentage = static_cast<int>(std::round(val));
            m_hasBattery = true;
        }
    }

    if (obj.contains(QStringLiteral("input_power"))) {
        m_bluettiInputWatts = parseJsonDouble(obj.value(QStringLiteral("input_power")), 0.0);
        m_bluettiInputPowerText = QStringLiteral("In: %1W").arg(static_cast<int>(std::round(m_bluettiInputWatts)));
    }

    if (obj.contains(QStringLiteral("output_power"))) {
        m_bluettiOutputWatts = parseJsonDouble(obj.value(QStringLiteral("output_power")), 0.0);
        m_bluettiOutputPowerText = QStringLiteral("Out: %1W").arg(static_cast<int>(std::round(m_bluettiOutputWatts)));
    }

    if (m_batteryPercentage <= 10 && !m_hasNotifiedLowBattery) {
        m_hasNotifiedLowBattery = true;
        QProcess::startDetached(
            QStringLiteral("notify-send"),
            QStringList() << QStringLiteral("-u") << QStringLiteral("critical")
                          << QStringLiteral("-a") << QStringLiteral("CatchyPills")
                          << QStringLiteral("Bluetti AC200 Low")
                          << QStringLiteral("Battery is at 10%. Grid power override recommended.")
        );
    } else if (m_batteryPercentage > 15) {
        m_hasNotifiedLowBattery = false;
    }

    Q_EMIT telemetryUpdated();
}

void SolarController::handleEntityUpdate(const QString &entityId,
                                         const QString &state,
                                         const QJsonObject &attributes,
                                         const QDateTime &lastUpdated)
{
    const QString genEntity = (m_config && !m_config->envValue(QStringLiteral("SOLAR_GEN_ENTITY")).trimmed().isEmpty())
                                  ? m_config->envValue(QStringLiteral("SOLAR_GEN_ENTITY")).trimmed()
                                  : QStringLiteral("sensor.beans_residence_plant_power");
    const QString loadEntity = (m_config && !m_config->envValue(QStringLiteral("SOLAR_LOAD_ENTITY")).trimmed().isEmpty())
                                   ? m_config->envValue(QStringLiteral("SOLAR_LOAD_ENTITY")).trimmed()
                                   : QStringLiteral("sensor.beans_residence_sensor_83128");
    const QString dailyGenEntity = (m_config && !m_config->envValue(QStringLiteral("SOLAR_DAILY_GEN_ENTITY")).trimmed().isEmpty())
                                       ? m_config->envValue(QStringLiteral("SOLAR_DAILY_GEN_ENTITY")).trimmed()
                                       : QStringLiteral("sensor.beans_residence_daily_yield_of_plant");
    const QString dailyLoadEntity = (m_config && !m_config->envValue(QStringLiteral("SOLAR_DAILY_LOAD_ENTITY")).trimmed().isEmpty())
                                        ? m_config->envValue(QStringLiteral("SOLAR_DAILY_LOAD_ENTITY")).trimmed()
                                        : QStringLiteral("sensor.beans_residence_daily_load_consumption");

    const QString unit = attributes.value(QStringLiteral("unit_of_measurement")).toString();
    const QDateTime ts = lastUpdated.isValid() ? lastUpdated : QDateTime::currentDateTime();
    bool ok = false;
    const double numericVal = state.trimmed().toDouble(&ok);

    auto toKw = [&unit](double val) {
        return (unit == QLatin1String("W")) ? (val / 1000.0) : val;
    };
    auto toKwh = [&unit](double val) {
        return (unit == QLatin1String("Wh")) ? (val / 1000.0) : val;
    };

    bool updated = false;

    if (entityId == genEntity) {
        m_generationKw = ok ? toKw(numericVal) : 0.0;
        m_solarLastUpdated = ts;
        updated = true;
    } else if (entityId == loadEntity) {
        m_consumptionKw = ok ? toKw(numericVal) : 0.0;
        m_solarLastUpdated = ts;
        updated = true;
    } else if (entityId == dailyGenEntity) {
        m_dailyGenerationKwh = ok ? toKwh(numericVal) : 0.0;
        m_dailyGenerationText = QStringLiteral("%1 kWh").arg(QString::number(m_dailyGenerationKwh, 'f', 1));
        updated = true;
    } else if (entityId == dailyLoadEntity) {
        m_dailyConsumptionKwh = ok ? toKwh(numericVal) : 0.0;
        m_dailyConsumptionText = QStringLiteral("%1 kWh").arg(QString::number(m_dailyConsumptionKwh, 'f', 1));
        updated = true;
    } else if (entityId == QLatin1String("sensor.grid_export_power")) {
        m_gridExportKw = ok ? toKw(numericVal) : 0.0;
        m_solarLastUpdated = ts;
        updated = true;
    } else if (entityId == QLatin1String("sensor.power_highest_peak_time_tomorrow")) {
        const QString rawState = state.trimmed();
        if (rawState.isEmpty() || rawState == QLatin1String("unknown") || rawState == QLatin1String("unavailable")) {
            m_tomorrowPeakTime = QStringLiteral("--");
        } else {
            const QDateTime dt = QDateTime::fromString(rawState, Qt::ISODate);
            m_tomorrowPeakTime = dt.isValid() ? dt.toLocalTime().toString(QStringLiteral("h:mm AP")) : QStringLiteral("--");
        }
        updated = true;
    } else if (entityId == QLatin1String("sensor.energy_production_tomorrow")) {
        if (ok && state != QLatin1String("unknown") && state != QLatin1String("unavailable")) {
            m_tomorrowSolarKwh = QStringLiteral("%1 kWh").arg(QString::number(numericVal, 'f', 1));
        } else {
            m_tomorrowSolarKwh = QStringLiteral("--");
        }
        updated = true;
    } else if (entityId == QLatin1String("sensor.ac200_battery_level")) {
        if (ok) {
            m_batteryPercentage = static_cast<int>(std::round(numericVal));
            m_hasBattery = true;
            if (m_batteryPercentage <= 10 && !m_hasNotifiedLowBattery) {
                m_hasNotifiedLowBattery = true;
                QProcess::startDetached(
                    QStringLiteral("notify-send"),
                    QStringList() << QStringLiteral("-u") << QStringLiteral("critical")
                                  << QStringLiteral("-a") << QStringLiteral("CatchyPills")
                                  << QStringLiteral("Bluetti AC200 Low")
                                  << QStringLiteral("Battery is at 10%. Grid power override recommended."));
            } else if (m_batteryPercentage > 15) {
                m_hasNotifiedLowBattery = false;
            }
        }
        m_bluettiLastUpdated = ts;
        updated = true;
    } else if (entityId == QLatin1String("sensor.ac200_total_input_power")) {
        m_bluettiInputWatts = ok ? numericVal : 0.0;
        m_bluettiInputPowerText = QStringLiteral("In: %1W").arg(static_cast<int>(std::round(m_bluettiInputWatts)));
        m_bluettiLastUpdated = ts;
        updated = true;
    } else if (entityId == QLatin1String("sensor.ac200_total_output_power")) {
        m_bluettiOutputWatts = ok ? numericVal : 0.0;
        m_bluettiOutputPowerText = QStringLiteral("Out: %1W").arg(static_cast<int>(std::round(m_bluettiOutputWatts)));
        m_bluettiLastUpdated = ts;
        updated = true;
    }

    if (!updated) {
        return;
    }

    recomputeSolarSummary();
    updateStaleStates();
    m_available = true;
    m_lastUpdatedText = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    Q_EMIT telemetryUpdated();
}

void SolarController::recomputeSolarSummary()
{
    m_generationText = QStringLiteral("%1 kW").arg(QString::number(m_generationKw, 'f', 1));
    m_consumptionText = QStringLiteral("%1 kW").arg(QString::number(m_consumptionKw, 'f', 1));

    const double diff = m_generationKw - m_consumptionKw;
    if (diff >= 0.05) {
        m_netText = QStringLiteral("+%1 kW").arg(QString::number(diff, 'f', 1));
    } else if (diff <= -0.05) {
        m_netText = QStringLiteral("%1 kW").arg(QString::number(std::abs(diff), 'f', 1));
    } else {
        m_netText = QStringLiteral("0.0 kW");
    }

    const double exportKw = (m_gridExportKw > 0.0) ? m_gridExportKw : std::max(0.0, diff);
    if (exportKw > 4.0 && !m_hasNotifiedPeakSolar) {
        m_hasNotifiedPeakSolar = true;
        QProcess::startDetached(QStringLiteral("notify-send"),
            QStringList() << QStringLiteral("-u") << QStringLiteral("normal")
                          << QStringLiteral("-a") << QStringLiteral("CatchyPills")
                          << QStringLiteral("Peak Solar Active")
                          << QStringLiteral("Exporting > 4kW. Good time to run heavy appliances."));
    } else if (exportKw < 2.0) {
        m_hasNotifiedPeakSolar = false;
    }
}

void SolarController::updateStaleStates()
{
    const QDateTime now = QDateTime::currentDateTime();
    constexpr qint64 kStaleThresholdSecs = 15 * 60;

    auto formatAge = [&now](const QDateTime &ts, bool &staleOut, QString &textOut) {
        if (!ts.isValid()) {
            staleOut = false;
            textOut.clear();
            return;
        }
        const qint64 secs = std::max<qint64>(0, ts.secsTo(now));
        const qint64 mins = secs / 60;
        staleOut = (secs > kStaleThresholdSecs);
        if (staleOut) {
            textOut = QStringLiteral("Stale (%1m ago)").arg(mins);
        } else if (mins > 0) {
            textOut = QStringLiteral("%1m ago").arg(mins);
        } else {
            textOut = QStringLiteral("Just now");
        }
    };

    const bool prevSolarStale = m_solarStale;
    const bool prevBluettiStale = m_bluettiStale;
    const QString prevSolarText = m_solarLastUpdatedText;
    const QString prevBluettiText = m_bluettiLastUpdatedText;

    formatAge(m_solarLastUpdated, m_solarStale, m_solarLastUpdatedText);
    formatAge(m_bluettiLastUpdated, m_bluettiStale, m_bluettiLastUpdatedText);

    if (prevSolarStale != m_solarStale || prevBluettiStale != m_bluettiStale
        || prevSolarText != m_solarLastUpdatedText || prevBluettiText != m_bluettiLastUpdatedText) {
        Q_EMIT telemetryUpdated();
    }
}

} // namespace catchypills::solar
