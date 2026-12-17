#pragma once

#include <QObject>
#include <QSettings>
#include <QString>

class QTimer;

namespace catchypills::hydration {

/**
 * Full-parity native hydration tracker & reminder engine (retiring YetiAmbush),
 * persisted in QSettings with scheduled/random ambush modes, quiet hours,
 * quote styles, audio cues, snooze/stop controls, and midnight rollover.
 */
class HydrationController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int currentMl READ currentMl NOTIFY hydrationChanged)
    Q_PROPERTY(int targetMl READ targetMl WRITE setTargetMl NOTIFY hydrationChanged)
    Q_PROPERTY(int amountPerDrinkMl READ amountPerDrinkMl WRITE setAmountPerDrinkMl NOTIFY hydrationChanged)
    Q_PROPERTY(int yetiSizeMl READ yetiSizeMl WRITE setYetiSizeMl NOTIFY hydrationChanged)
    Q_PROPERTY(int drinksLoggedToday READ drinksLoggedToday NOTIFY hydrationChanged)
    Q_PROPERTY(double progress READ progress NOTIFY hydrationChanged)
    Q_PROPERTY(QString lastLoggedText READ lastLoggedText NOTIFY hydrationChanged)

    Q_PROPERTY(bool remindersEnabled READ remindersEnabled WRITE setRemindersEnabled NOTIFY hydrationChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY hydrationChanged)
    Q_PROPERTY(int scheduledIntervalMin READ scheduledIntervalMin WRITE setScheduledIntervalMin NOTIFY hydrationChanged)
    Q_PROPERTY(int randomMin READ randomMin WRITE setRandomMin NOTIFY hydrationChanged)
    Q_PROPERTY(int randomMax READ randomMax WRITE setRandomMax NOTIFY hydrationChanged)
    Q_PROPERTY(QString quietStart READ quietStart WRITE setQuietStart NOTIFY hydrationChanged)
    Q_PROPERTY(QString quietEnd READ quietEnd WRITE setQuietEnd NOTIFY hydrationChanged)
    Q_PROPERTY(QString quoteStyle READ quoteStyle WRITE setQuoteStyle NOTIFY hydrationChanged)
    Q_PROPERTY(QString customQuote READ customQuote WRITE setCustomQuote NOTIFY hydrationChanged)
    Q_PROPERTY(bool playSound READ playSound WRITE setPlaySound NOTIFY hydrationChanged)
    Q_PROPERTY(QString engineState READ engineState NOTIFY hydrationChanged)
    Q_PROPERTY(QString snoozeReason READ snoozeReason NOTIFY hydrationChanged)
    Q_PROPERTY(int remainingMinutes READ remainingMinutes NOTIFY hydrationChanged)
    Q_PROPERTY(bool inQuietHours READ isInQuietHours NOTIFY hydrationChanged)
    Q_PROPERTY(bool reminderOverdue READ isReminderOverdue NOTIFY hydrationChanged)

public:
    static constexpr int kDefaultTargetMl = 2000;
    static constexpr int kDefaultDrinkMl = 250;
    static constexpr int kDefaultYetiMl = 1390;

    explicit HydrationController(QObject *parent = nullptr);

    int currentMl() const noexcept { return m_currentMl; }
    int targetMl() const noexcept { return m_targetMl; }
    int amountPerDrinkMl() const noexcept { return m_amountPerDrinkMl; }
    int yetiSizeMl() const noexcept { return m_yetiSizeMl; }
    int drinksLoggedToday() const noexcept { return m_drinksLoggedToday; }
    double progress() const noexcept;
    QString lastLoggedText() const { return m_lastLoggedText; }

    bool remindersEnabled() const noexcept { return m_remindersEnabled; }
    int mode() const noexcept { return m_mode; }
    int scheduledIntervalMin() const noexcept { return m_scheduledIntervalMin; }
    int randomMin() const noexcept { return m_randomMin; }
    int randomMax() const noexcept { return m_randomMax; }
    QString quietStart() const { return m_quietStart; }
    QString quietEnd() const { return m_quietEnd; }
    QString quoteStyle() const { return m_quoteStyle; }
    QString customQuote() const { return m_customQuote; }
    bool playSound() const noexcept { return m_playSound; }
    QString engineState() const { return m_engineState; }
    QString snoozeReason() const { return m_snoozeReason; }
    int remainingMinutes() const noexcept;
    bool isInQuietHours() const;
    bool isReminderOverdue() const noexcept { return m_reminderOverdue; }

    void setTargetMl(int ml);
    void setAmountPerDrinkMl(int ml);
    void setYetiSizeMl(int ml);
    void setRemindersEnabled(bool enabled);
    void setMode(int mode);
    void setScheduledIntervalMin(int minutes);
    void setRandomMin(int minutes);
    void setRandomMax(int minutes);
    void setQuietStart(const QString &hhmm);
    void setQuietEnd(const QString &hhmm);
    void setQuoteStyle(const QString &style);
    void setCustomQuote(const QString &quote);
    void setPlaySound(bool enabled);

    Q_INVOKABLE void addWater(int ml);
    Q_INVOKABLE void logDefaultDrink();
    Q_INVOKABLE void logYeti();
    Q_INVOKABLE void resetToday();
    Q_INVOKABLE void snooze(int minutes, const QString &label = QString());
    Q_INVOKABLE void snoozeRestOfDay();
    Q_INVOKABLE void stopForNow();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void sendTestReminder();

Q_SIGNALS:
    void hydrationChanged();

private Q_SLOTS:
    void onTick();

private:
    void loadState();
    void migrateFromYetiAmbushIfNeeded();
    void saveState();
    bool checkMidnightReset();
    void updateLastLoggedText();
    void scheduleNextInterval();
    int calculateIntervalMinutes() const;
    void triggerAmbush(bool isTest = false);
    void sendGoalCelebration(int consumed, int goal);
    QString selectQuote() const;
    QString resolveIconPath() const;
    QString resolveSoundPath() const;
    void playAlertSound() const;

    QSettings m_settings;
    QTimer *m_tickTimer{nullptr};
    int m_currentMl{0};
    int m_targetMl{kDefaultTargetMl};
    int m_amountPerDrinkMl{kDefaultDrinkMl};
    int m_yetiSizeMl{kDefaultYetiMl};
    int m_drinksLoggedToday{0};
    QString m_lastDate;
    qint64 m_lastLoggedEpoch{0};
    QString m_lastLoggedText{QStringLiteral("--")};

    bool m_remindersEnabled{true};
    int m_mode{2}; // 1 = Scheduled, 2 = Random Ambush
    int m_scheduledIntervalMin{45};
    int m_randomMin{10};
    int m_randomMax{60};
    QString m_quietStart{QStringLiteral("04:30")};
    QString m_quietEnd{QStringLiteral("06:00")};
    QString m_quoteStyle{QStringLiteral("Unhinged")};
    QString m_customQuote{QStringLiteral("Please drink some water.")};
    bool m_playSound{true};

    QString m_engineState{QStringLiteral("active")}; // "active", "snoozed", "stopped"
    QString m_snoozeReason;
    qint64 m_targetTimestamp{0};
    bool m_reminderOverdue{false};
};

} // namespace catchypills::hydration
