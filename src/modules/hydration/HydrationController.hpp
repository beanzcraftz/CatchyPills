#pragma once

#include <QObject>
#include <QSettings>
#include <QString>

class QTimer;

namespace catchypills::hydration {

/**
 * Native daily hydration tracker (replacing YetiAmbush) persisted in QSettings
 * with midnight auto-reset and optional 90-minute daytime reminders.
 */
class HydrationController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int currentMl READ currentMl NOTIFY hydrationChanged)
    Q_PROPERTY(int targetMl READ targetMl WRITE setTargetMl NOTIFY hydrationChanged)
    Q_PROPERTY(double progress READ progress NOTIFY hydrationChanged)
    Q_PROPERTY(bool remindersEnabled READ remindersEnabled WRITE setRemindersEnabled NOTIFY hydrationChanged)
    Q_PROPERTY(QString lastLoggedText READ lastLoggedText NOTIFY hydrationChanged)

public:
    static constexpr int kDefaultTargetMl = 3000;
    static constexpr int kReminderIntervalSecs = 90 * 60;

    explicit HydrationController(QObject *parent = nullptr);

    int currentMl() const noexcept { return m_currentMl; }
    int targetMl() const noexcept { return m_targetMl; }
    double progress() const noexcept;
    bool remindersEnabled() const noexcept { return m_remindersEnabled; }
    QString lastLoggedText() const { return m_lastLoggedText; }

    void setTargetMl(int ml);
    void setRemindersEnabled(bool enabled);

    Q_INVOKABLE void addWater(int ml);
    Q_INVOKABLE void resetToday();

Q_SIGNALS:
    void hydrationChanged();

private Q_SLOTS:
    void onCheckTick();

private:
    void loadState();
    void saveState();
    bool checkMidnightReset();
    void updateLastLoggedText();

    QSettings m_settings;
    QTimer *m_checkTimer{nullptr};
    int m_currentMl{0};
    int m_targetMl{kDefaultTargetMl};
    QString m_lastDate;
    qint64 m_lastLoggedEpoch{0};
    bool m_remindersEnabled{true};
    bool m_reminderSentForWindow{false};
    QString m_lastLoggedText{QStringLiteral("--")};
};

} // namespace catchypills::hydration
