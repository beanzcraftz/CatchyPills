#include "HydrationController.hpp"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTime>
#include <QTimer>

#include <algorithm>

namespace catchypills::hydration {

namespace {

const QStringList kUnhingedQuotes{
    QStringLiteral("HEY DRINK SOME MF WATER!"),
    QStringLiteral("Your brain is currently functioning on 90% dust. Fix it."),
    QStringLiteral("You are basically a complicated houseplant with anxiety. Water yourself."),
    QStringLiteral("Hydrate or diedrate. The choice is yours."),
    QStringLiteral("Warning: User is approaching raisin status. Please add water."),
    QStringLiteral("I know you are hyperfocusing, but your kidneys are staging a protest. Chug."),
    QStringLiteral("This is your required dopamine delivery fluid. Drink up."),
    QStringLiteral("Stop what you are doing. Drink the Yeti. You know which one."),
    QStringLiteral("Error 404: Hydration not found. Please reboot with H2O."),
    QStringLiteral("Take a sip right now, or I will close all your browser tabs. Just kidding, but seriously drink."),
    QStringLiteral("Your blood is currently the consistency of pancake syrup. Thin it out."),
    QStringLiteral("Do it for the dopamine."),
};

const QStringList kPoliteQuotes{
    QStringLiteral("It's time for a water break."),
    QStringLiteral("Please take a moment to hydrate."),
    QStringLiteral("A gentle reminder to drink some water."),
    QStringLiteral("Staying hydrated helps you focus."),
    QStringLiteral("Refresh yourself with a sip of water."),
};

} // namespace

HydrationController::HydrationController(QObject *parent)
    : QObject(parent)
    , m_settings(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                     + QStringLiteral("/CatchyPills/CatchyPills.conf"),
                 QSettings::IniFormat)
    , m_tickTimer(new QTimer(this))
{
    migrateFromYetiAmbushIfNeeded();
    loadState();
    checkMidnightReset();
    if (m_remindersEnabled && m_engineState == QLatin1String("active") && m_targetTimestamp <= 0) {
        scheduleNextInterval();
    }

    m_tickTimer->setInterval(15000);
    connect(m_tickTimer, &QTimer::timeout, this, &HydrationController::onTick);
    m_tickTimer->start();
}

void HydrationController::migrateFromYetiAmbushIfNeeded()
{
    if (m_settings.value(QStringLiteral("Hydration/migratedYetiAmbush"), false).toBool()) {
        return;
    }
    const QString yetiPath = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                             + QStringLiteral("/yetiambush/config.json");
    QFile file(yetiPath);
    if (file.exists() && file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            if (obj.contains(QStringLiteral("mode"))) {
                m_settings.setValue(QStringLiteral("Hydration/mode"), obj.value(QStringLiteral("mode")).toInt(2));
            }
            if (obj.contains(QStringLiteral("scheduled_interval"))) {
                m_settings.setValue(QStringLiteral("Hydration/scheduledIntervalMin"), obj.value(QStringLiteral("scheduled_interval")).toInt(45));
            }
            if (obj.contains(QStringLiteral("random_min"))) {
                m_settings.setValue(QStringLiteral("Hydration/randomMin"), obj.value(QStringLiteral("random_min")).toInt(10));
            }
            if (obj.contains(QStringLiteral("random_max"))) {
                m_settings.setValue(QStringLiteral("Hydration/randomMax"), obj.value(QStringLiteral("random_max")).toInt(60));
            }
            if (obj.contains(QStringLiteral("quiet_start"))) {
                m_settings.setValue(QStringLiteral("Hydration/quietStart"), obj.value(QStringLiteral("quiet_start")).toString(QStringLiteral("04:30")));
            }
            if (obj.contains(QStringLiteral("quiet_end"))) {
                m_settings.setValue(QStringLiteral("Hydration/quietEnd"), obj.value(QStringLiteral("quiet_end")).toString(QStringLiteral("06:00")));
            }
            if (obj.contains(QStringLiteral("quote_style"))) {
                m_settings.setValue(QStringLiteral("Hydration/quoteStyle"), obj.value(QStringLiteral("quote_style")).toString(QStringLiteral("Unhinged")));
            }
            if (obj.contains(QStringLiteral("custom_quote"))) {
                m_settings.setValue(QStringLiteral("Hydration/customQuote"), obj.value(QStringLiteral("custom_quote")).toString(QStringLiteral("Please drink some water.")));
            }
            if (obj.contains(QStringLiteral("daily_goal_ml"))) {
                m_settings.setValue(QStringLiteral("Hydration/targetMl"), obj.value(QStringLiteral("daily_goal_ml")).toInt(kDefaultTargetMl));
            }
            if (obj.contains(QStringLiteral("amount_per_drink_ml"))) {
                m_settings.setValue(QStringLiteral("Hydration/amountPerDrinkMl"), obj.value(QStringLiteral("amount_per_drink_ml")).toInt(kDefaultDrinkMl));
            }
            if (obj.contains(QStringLiteral("yeti_size_ml"))) {
                m_settings.setValue(QStringLiteral("Hydration/yetiSizeMl"), obj.value(QStringLiteral("yeti_size_ml")).toInt(kDefaultYetiMl));
            }
            if (obj.contains(QStringLiteral("play_sound"))) {
                m_settings.setValue(QStringLiteral("Hydration/playSound"), obj.value(QStringLiteral("play_sound")).toBool(true));
            }
            if (obj.value(QStringLiteral("last_drink_date")).toString() == QDate::currentDate().toString(Qt::ISODate)) {
                const int existingMl = m_settings.value(QStringLiteral("Hydration/currentMl"), 0).toInt();
                const int yetiMl = obj.value(QStringLiteral("consumed_today_ml")).toInt(0);
                if (yetiMl > existingMl) {
                    m_settings.setValue(QStringLiteral("Hydration/currentMl"), yetiMl);
                }
            }
        }
    }
    m_settings.setValue(QStringLiteral("Hydration/migratedYetiAmbush"), true);
    m_settings.sync();
}

double HydrationController::progress() const noexcept
{
    if (m_targetMl <= 0) {
        return 0.0;
    }
    return std::clamp(static_cast<double>(m_currentMl) / static_cast<double>(m_targetMl), 0.0, 1.0);
}

int HydrationController::remainingMinutes() const noexcept
{
    if (m_engineState == QLatin1String("stopped") || !m_remindersEnabled || m_targetTimestamp <= 0) {
        return 0;
    }
    const qint64 secs = std::max<qint64>(0, m_targetTimestamp - QDateTime::currentSecsSinceEpoch());
    return static_cast<int>((secs + 59) / 60);
}

bool HydrationController::isInQuietHours() const
{
    const QTime startTime = QTime::fromString(m_quietStart, QStringLiteral("HH:mm"));
    const QTime endTime = QTime::fromString(m_quietEnd, QStringLiteral("HH:mm"));
    if (!startTime.isValid() || !endTime.isValid() || startTime == endTime) {
        return false;
    }
    const QTime now = QTime::currentTime();
    if (startTime < endTime) {
        return now >= startTime && now <= endTime;
    }
    return now >= startTime || now <= endTime;
}

void HydrationController::loadState()
{
    m_currentMl = std::max(0, m_settings.value(QStringLiteral("Hydration/currentMl"), 0).toInt());
    m_targetMl = std::clamp(m_settings.value(QStringLiteral("Hydration/targetMl"), kDefaultTargetMl).toInt(), 500, 10000);
    m_amountPerDrinkMl = std::clamp(m_settings.value(QStringLiteral("Hydration/amountPerDrinkMl"), kDefaultDrinkMl).toInt(), 25, 2000);
    m_yetiSizeMl = std::clamp(m_settings.value(QStringLiteral("Hydration/yetiSizeMl"), kDefaultYetiMl).toInt(), 100, 5000);
    m_drinksLoggedToday = std::max(0, m_settings.value(QStringLiteral("Hydration/drinksLoggedToday"), 0).toInt());
    m_lastDate = m_settings.value(QStringLiteral("Hydration/lastDate"), QDate::currentDate().toString(Qt::ISODate)).toString();
    m_lastLoggedEpoch = m_settings.value(QStringLiteral("Hydration/lastLoggedEpoch"), 0).toLongLong();

    m_remindersEnabled = m_settings.value(QStringLiteral("Hydration/remindersEnabled"), true).toBool();
    m_mode = std::clamp(m_settings.value(QStringLiteral("Hydration/mode"), 2).toInt(), 1, 2);
    m_scheduledIntervalMin = std::clamp(m_settings.value(QStringLiteral("Hydration/scheduledIntervalMin"), 45).toInt(), 1, 240);
    m_randomMin = std::clamp(m_settings.value(QStringLiteral("Hydration/randomMin"), 10).toInt(), 1, 240);
    m_randomMax = std::clamp(m_settings.value(QStringLiteral("Hydration/randomMax"), 60).toInt(), 1, 240);
    m_quietStart = m_settings.value(QStringLiteral("Hydration/quietStart"), QStringLiteral("04:30")).toString();
    m_quietEnd = m_settings.value(QStringLiteral("Hydration/quietEnd"), QStringLiteral("06:00")).toString();
    m_quoteStyle = m_settings.value(QStringLiteral("Hydration/quoteStyle"), QStringLiteral("Unhinged")).toString();
    m_customQuote = m_settings.value(QStringLiteral("Hydration/customQuote"), QStringLiteral("Please drink some water.")).toString();
    m_playSound = m_settings.value(QStringLiteral("Hydration/playSound"), true).toBool();
    m_engineState = m_remindersEnabled ? QStringLiteral("active") : QStringLiteral("stopped");

    updateLastLoggedText();
}

void HydrationController::saveState()
{
    m_settings.setValue(QStringLiteral("Hydration/currentMl"), m_currentMl);
    m_settings.setValue(QStringLiteral("Hydration/targetMl"), m_targetMl);
    m_settings.setValue(QStringLiteral("Hydration/amountPerDrinkMl"), m_amountPerDrinkMl);
    m_settings.setValue(QStringLiteral("Hydration/yetiSizeMl"), m_yetiSizeMl);
    m_settings.setValue(QStringLiteral("Hydration/drinksLoggedToday"), m_drinksLoggedToday);
    m_settings.setValue(QStringLiteral("Hydration/lastDate"), m_lastDate);
    m_settings.setValue(QStringLiteral("Hydration/lastLoggedEpoch"), m_lastLoggedEpoch);
    m_settings.setValue(QStringLiteral("Hydration/remindersEnabled"), m_remindersEnabled);
    m_settings.setValue(QStringLiteral("Hydration/mode"), m_mode);
    m_settings.setValue(QStringLiteral("Hydration/scheduledIntervalMin"), m_scheduledIntervalMin);
    m_settings.setValue(QStringLiteral("Hydration/randomMin"), m_randomMin);
    m_settings.setValue(QStringLiteral("Hydration/randomMax"), m_randomMax);
    m_settings.setValue(QStringLiteral("Hydration/quietStart"), m_quietStart);
    m_settings.setValue(QStringLiteral("Hydration/quietEnd"), m_quietEnd);
    m_settings.setValue(QStringLiteral("Hydration/quoteStyle"), m_quoteStyle);
    m_settings.setValue(QStringLiteral("Hydration/customQuote"), m_customQuote);
    m_settings.setValue(QStringLiteral("Hydration/playSound"), m_playSound);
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
    m_drinksLoggedToday = 0;
    m_reminderOverdue = false;
    if (m_engineState == QLatin1String("snoozed") && m_snoozeReason == QLatin1String("Rest of Day")) {
        m_engineState = QStringLiteral("active");
        m_snoozeReason.clear();
        scheduleNextInterval();
    }
    updateLastLoggedText();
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
    m_lastLoggedText = QDateTime::fromSecsSinceEpoch(m_lastLoggedEpoch).toString(QStringLiteral("HH:mm"));
}

int HydrationController::calculateIntervalMinutes() const
{
    if (m_mode == 1) {
        return std::max(1, m_scheduledIntervalMin);
    }
    const int lo = std::min(m_randomMin, m_randomMax);
    const int hi = std::max(m_randomMin, m_randomMax);
    if (lo == hi) {
        return std::max(1, lo);
    }
    return QRandomGenerator::global()->bounded(lo, hi + 1);
}

void HydrationController::scheduleNextInterval()
{
    const int mins = calculateIntervalMinutes();
    m_targetTimestamp = QDateTime::currentSecsSinceEpoch() + (static_cast<qint64>(mins) * 60);
    m_reminderOverdue = false;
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

void HydrationController::setAmountPerDrinkMl(int ml)
{
    const int clamped = std::clamp(ml, 25, 2000);
    if (m_amountPerDrinkMl == clamped) {
        return;
    }
    m_amountPerDrinkMl = clamped;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setYetiSizeMl(int ml)
{
    const int clamped = std::clamp(ml, 100, 5000);
    if (m_yetiSizeMl == clamped) {
        return;
    }
    m_yetiSizeMl = clamped;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setRemindersEnabled(bool enabled)
{
    if (m_remindersEnabled == enabled) {
        return;
    }
    m_remindersEnabled = enabled;
    if (enabled) {
        resume();
    } else {
        stopForNow();
    }
}

void HydrationController::setMode(int mode)
{
    const int clamped = std::clamp(mode, 1, 2);
    if (m_mode == clamped) {
        return;
    }
    m_mode = clamped;
    if (m_engineState == QLatin1String("active")) {
        scheduleNextInterval();
    }
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setScheduledIntervalMin(int minutes)
{
    const int clamped = std::clamp(minutes, 1, 240);
    if (m_scheduledIntervalMin == clamped) {
        return;
    }
    m_scheduledIntervalMin = clamped;
    if (m_engineState == QLatin1String("active") && m_mode == 1) {
        scheduleNextInterval();
    }
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setRandomMin(int minutes)
{
    const int clamped = std::clamp(minutes, 1, 240);
    if (m_randomMin == clamped) {
        return;
    }
    m_randomMin = clamped;
    if (m_engineState == QLatin1String("active") && m_mode == 2) {
        scheduleNextInterval();
    }
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setRandomMax(int minutes)
{
    const int clamped = std::clamp(minutes, 1, 240);
    if (m_randomMax == clamped) {
        return;
    }
    m_randomMax = clamped;
    if (m_engineState == QLatin1String("active") && m_mode == 2) {
        scheduleNextInterval();
    }
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setQuietStart(const QString &hhmm)
{
    const QTime t = QTime::fromString(hhmm.trimmed(), QStringLiteral("HH:mm"));
    if (!t.isValid()) {
        return;
    }
    const QString formatted = t.toString(QStringLiteral("HH:mm"));
    if (m_quietStart == formatted) {
        return;
    }
    m_quietStart = formatted;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setQuietEnd(const QString &hhmm)
{
    const QTime t = QTime::fromString(hhmm.trimmed(), QStringLiteral("HH:mm"));
    if (!t.isValid()) {
        return;
    }
    const QString formatted = t.toString(QStringLiteral("HH:mm"));
    if (m_quietEnd == formatted) {
        return;
    }
    m_quietEnd = formatted;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setQuoteStyle(const QString &style)
{
    if (m_quoteStyle == style) {
        return;
    }
    m_quoteStyle = style;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setCustomQuote(const QString &quote)
{
    if (m_customQuote == quote) {
        return;
    }
    m_customQuote = quote;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::setPlaySound(bool enabled)
{
    if (m_playSound == enabled) {
        return;
    }
    m_playSound = enabled;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::addWater(int ml)
{
    checkMidnightReset();
    const bool wasBelow = m_currentMl < m_targetMl;
    m_currentMl = std::max(0, m_currentMl + ml);
    if (ml > 0) {
        ++m_drinksLoggedToday;
        m_lastLoggedEpoch = QDateTime::currentSecsSinceEpoch();
        m_reminderOverdue = false;
        if (m_engineState == QLatin1String("active") && m_remindersEnabled) {
            scheduleNextInterval();
        }
    } else if (ml < 0 && m_currentMl == 0) {
        m_drinksLoggedToday = 0;
    }
    updateLastLoggedText();
    saveState();
    Q_EMIT hydrationChanged();

    if (wasBelow && m_currentMl >= m_targetMl) {
        sendGoalCelebration(m_currentMl, m_targetMl);
    }
}

void HydrationController::logDefaultDrink()
{
    addWater(m_amountPerDrinkMl);
}

void HydrationController::logYeti()
{
    addWater(m_yetiSizeMl);
}

void HydrationController::resetToday()
{
    m_lastDate = QDate::currentDate().toString(Qt::ISODate);
    m_currentMl = 0;
    m_drinksLoggedToday = 0;
    m_reminderOverdue = false;
    updateLastLoggedText();
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::snooze(int minutes, const QString &label)
{
    m_engineState = QStringLiteral("snoozed");
    m_snoozeReason = label.isEmpty() ? QStringLiteral("%1m").arg(minutes) : label;
    m_targetTimestamp = QDateTime::currentSecsSinceEpoch() + (static_cast<qint64>(std::max(1, minutes)) * 60);
    m_reminderOverdue = false;
    Q_EMIT hydrationChanged();
}

void HydrationController::snoozeRestOfDay()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime tomorrow(now.date().addDays(1), QTime(0, 0, 5));
    m_engineState = QStringLiteral("snoozed");
    m_snoozeReason = QStringLiteral("Rest of Day");
    m_targetTimestamp = tomorrow.toSecsSinceEpoch();
    m_reminderOverdue = false;
    Q_EMIT hydrationChanged();
}

void HydrationController::stopForNow()
{
    m_remindersEnabled = false;
    m_engineState = QStringLiteral("stopped");
    m_snoozeReason = QStringLiteral("Stopped");
    m_targetTimestamp = 0;
    m_reminderOverdue = false;
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::resume()
{
    m_remindersEnabled = true;
    m_engineState = QStringLiteral("active");
    m_snoozeReason.clear();
    scheduleNextInterval();
    saveState();
    Q_EMIT hydrationChanged();
}

void HydrationController::sendTestReminder()
{
    triggerAmbush(true);
}

void HydrationController::onTick()
{
    checkMidnightReset();
    if (!m_remindersEnabled || m_engineState == QLatin1String("stopped")) {
        return;
    }

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (m_targetTimestamp > 0 && now >= m_targetTimestamp) {
        if (m_engineState == QLatin1String("snoozed")) {
            m_engineState = QStringLiteral("active");
            m_snoozeReason.clear();
        }
        if (isInQuietHours()) {
            m_targetTimestamp = now + 300;
            Q_EMIT hydrationChanged();
            return;
        }
        triggerAmbush(false);
        scheduleNextInterval();
        Q_EMIT hydrationChanged();
        return;
    }

    Q_EMIT hydrationChanged();
}

QString HydrationController::selectQuote() const
{
    if (m_quoteStyle == QLatin1String("Polite")) {
        return kPoliteQuotes.at(QRandomGenerator::global()->bounded(kPoliteQuotes.size()));
    }
    if (m_quoteStyle == QLatin1String("Custom")) {
        return m_customQuote.trimmed().isEmpty()
            ? QStringLiteral("Please drink some water.")
            : m_customQuote;
    }
    if (m_quoteStyle == QLatin1String("Mixed")) {
        const QStringList combined = kUnhingedQuotes + kPoliteQuotes;
        return combined.at(QRandomGenerator::global()->bounded(combined.size()));
    }
    return kUnhingedQuotes.at(QRandomGenerator::global()->bounded(kUnhingedQuotes.size()));
}

QString HydrationController::resolveIconPath() const
{
    const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    const QStringList candidates{
        cfgDir + QStringLiteral("/yetiambush/icon.png"),
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons/yetiambush.png"),
        QStringLiteral("catchypills"),
    };
    for (const QString &p : candidates) {
        if (p.startsWith(QLatin1Char('/')) && QFileInfo::exists(p)) {
            return p;
        }
    }
    return QStringLiteral("catchypills");
}

QString HydrationController::resolveSoundPath() const
{
    const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    const QStringList candidates{
        cfgDir + QStringLiteral("/yetiambush/drop.wav"),
        QStringLiteral("/mnt/Windows_C/STYFF/Apps/YetiAmbush/drop.wav"),
        QStringLiteral("/usr/share/sounds/freedesktop/stereo/message.oga"),
    };
    for (const QString &p : candidates) {
        if (QFileInfo::exists(p)) {
            return p;
        }
    }
    return {};
}

void HydrationController::playAlertSound() const
{
    if (!m_playSound) {
        return;
    }
    const QString soundPath = resolveSoundPath();
    if (soundPath.isEmpty()) {
        return;
    }
    for (const char *player : {"pw-play", "paplay", "aplay"}) {
        const QString bin = QStandardPaths::findExecutable(QString::fromLatin1(player));
        if (!bin.isEmpty()) {
            QProcess::startDetached(bin, {soundPath});
            return;
        }
    }
}

void HydrationController::triggerAmbush(bool isTest)
{
    playAlertSound();
    m_reminderOverdue = !isTest;
    const QString title = isTest
        ? QStringLiteral("💧 YetiAmbush Test Reminder")
        : QStringLiteral("💧 Hydration Check");
    const QString body = selectQuote();
    QProcess::startDetached(
        QStringLiteral("notify-send"),
        {QStringLiteral("-u"), QStringLiteral("critical"),
         QStringLiteral("-a"), QStringLiteral("CatchyPills"),
         QStringLiteral("-i"), resolveIconPath(),
         title, body});
}

void HydrationController::sendGoalCelebration(int consumed, int goal)
{
    playAlertSound();
    QProcess::startDetached(
        QStringLiteral("notify-send"),
        {QStringLiteral("-u"), QStringLiteral("normal"),
         QStringLiteral("-a"), QStringLiteral("CatchyPills"),
         QStringLiteral("-i"), resolveIconPath(),
         QStringLiteral("🎉 Daily Hydration Goal Reached!"),
         QStringLiteral("%1 / %2 ml logged today. Nice work!").arg(consumed).arg(goal)});
}

} // namespace catchypills::hydration
