#include "HydrationController.hpp"

#include <QDate>
#include <QDateTime>
#include <QProcess>
#include <QStandardPaths>
#include <QTime>
#include <QTimer>

#include <algorithm>

namespace catchypills::hydration {

HydrationController::HydrationController(QObject *parent)
    : QObject(parent)
    , m_settings(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                     + QStringLiteral("/CatchyPills/CatchyPills.conf"),
                 QSettings::IniFormat)
    , m_checkTimer(new QTimer(this))
{
    loadState();
    checkMidnightReset();

    m_checkTimer->setInterval(60000);
    connect(m_checkTimer, &QTimer::timeout, this, &HydrationController::onCheckTick);
    m_checkTimer->start();
}

double HydrationController::progress() const noexcept
{
    if (m_targetMl <= 0) {
        return 0.0;
    }
    return std::clamp(static_cast<double>(m_currentMl) / static_cast<double>(m_targetMl), 0.0, 1.0);
}

void HydrationController::loadState()
{
    m_currentMl = std::max(0, m_settings.value(QStringLiteral("Hydration/currentMl"), 0).toInt());
    m_targetMl = std::clamp(
        m_settings.value(QStringLiteral("Hydration/targetMl"), kDefaultTargetMl).toInt(), 500, 10000);
    m_lastDate = m_settings.value(QStringLiteral("Hydration/lastDate"),
                                  QDate::currentDate().toString(Qt::ISODate)).toString();
    m_lastLoggedEpoch = m_settings.value(QStringLiteral("Hydration/lastLoggedEpoch"), 0).toLongLong();
    m_remindersEnabled = m_settings.value(QStringLiteral("Hydration/remindersEnabled"), true).toBool();
    m_reminderSentForWindow = m_settings.value(QStringLiteral("Hydration/reminderSent"), false).toBool();

    if (m_lastLoggedEpoch <= 0) {
        m_lastLoggedEpoch = QDateTime::currentSecsSinceEpoch();
        m_settings.setValue(QStringLiteral("Hydration/lastLoggedEpoch"), m_lastLoggedEpoch);
    }
    updateLastLoggedText();
}

void HydrationController::saveState()
{
    m_settings.setValue(QStringLiteral("Hydration/currentMl"), m_currentMl);
    m_settings.setValue(QStringLiteral("Hydration/targetMl"), m_targetMl);
    m_settings.setValue(QStringLiteral("Hydration/lastDate"), m_lastDate);
    m_settings.setValue(QStringLiteral("Hydration/lastLoggedEpoch"), m_lastLoggedEpoch);
    m_settings.setValue(QStringLiteral("Hydration/remindersEnabled"), m_remindersEnabled);
    m_settings.setValue(QStringLiteral("Hydration/reminderSent"), m_reminderSentForWindow);
    m_settings.sync();
}

bool HydrationController::checkMidnightReset()
{
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    if (m_lastDate == today) {
        return false;
    }
    m_lastDate = today;
    m_currentMl = 0;
    m_reminderSentForWindow = false;
    saveState();
    Q_EMIT hydrationChanged();
    return true;
}

void HydrationController::updateLastLoggedText()
{
    if (m_currentMl <= 0 || m_lastLoggedEpoch <= 0) {
        m_lastLoggedText = QStringLiteral("--");
        return;
    }
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(m_lastLoggedEpoch);
    m_lastLoggedText = dt.toString(QStringLiteral("HH:mm"));
}

void HydrationController::setTargetMl(int ml)
{
    const int clamped = std::clamp(ml, 500, 10000);
    if (m_targetMl == clamped) {
        return;
    }
    m_targetMl = clamped;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setRemindersEnabled(bool enabled)
{
    if (m_remindersEnabled == enabled) {
        return;
    }
    m_remindersEnabled = enabled;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::addWater(int ml)
{
    checkMidnightReset();
    const int nextVal = std::max(0, m_currentMl + ml);
    m_currentMl = nextVal;
    if (ml > 0) {
        m_lastLoggedEpoch = QDateTime::currentSecsSinceEpoch();
        m_reminderSentForWindow = false;
    }
    updateLastLoggedText();
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::resetToday()
{
    m_lastDate = QDate::currentDate().toString(Qt::ISODate);
    m_currentMl = 0;
    m_reminderSentForWindow = false;
    updateLastLoggedText();
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::onCheckTick()
{
    checkMidnightReset();

    if (!m_remindersEnabled || m_reminderSentForWindow) {
        return;
    }

    const int hour = QTime::currentTime().hour();
    if (hour < 7 || hour >= 20) {
        return;
    }

    const qint64 nowEpoch = QDateTime::currentSecsSinceEpoch();
    if ((nowEpoch - m_lastLoggedEpoch) >= kReminderIntervalSecs) {
        m_reminderSentForWindow = true;
        saveState();
        QProcess::startDetached(
            QStringLiteral("notify-send"),
            QStringList() << QStringLiteral("-a") << QStringLiteral("CatchyPills")
                          << QStringLiteral("Hydration Check")
                          << QStringLiteral("Time to hit the Yeti bottle."));
    }
}

} // namespace catchypills::hydration
