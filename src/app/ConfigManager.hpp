#pragma once

#include <QHash>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace catchypills::app {

/**
 * Persistent user preferences stored in ~/.config/CatchyPills/CatchyPills.conf
 * via QSettings, with real-time desktop autostart synchronization.
 */
class ConfigManager final : public QObject
{
    Q_OBJECT

    // Display & Position
    Q_PROPERTY(QStringList availableMonitors READ availableMonitors NOTIFY availableMonitorsChanged)
    Q_PROPERTY(QString targetMonitor READ targetMonitor WRITE setTargetMonitor NOTIFY targetMonitorChanged)
    Q_PROPERTY(int horizontalOffset READ horizontalOffset WRITE setHorizontalOffset NOTIFY horizontalOffsetChanged)
    Q_PROPERTY(int topMargin READ topMargin WRITE setTopMargin NOTIFY topMarginChanged)
    Q_PROPERTY(int posX READ posX NOTIFY positionChanged)
    Q_PROPERTY(int posY READ posY NOTIFY positionChanged)
    Q_PROPERTY(bool hasCustomPosition READ hasCustomPosition NOTIFY positionChanged)
    Q_PROPERTY(int collapseDelayMs READ collapseDelayMs WRITE setCollapseDelayMs NOTIFY collapseDelayMsChanged)
    Q_PROPERTY(bool autoHideFullscreen READ autoHideFullscreen WRITE setAutoHideFullscreen NOTIFY autoHideFullscreenChanged)

    // Clipboard
    Q_PROPERTY(bool clipboardPaused READ clipboardPaused WRITE setClipboardPaused NOTIFY clipboardPausedChanged)

    // OmniShot Capture & System
    Q_PROPERTY(QString screenshotsDir READ screenshotsDir WRITE setScreenshotsDir NOTIFY screenshotsDirChanged)
    Q_PROPERTY(bool autoCopyCapture READ autoCopyCapture WRITE setAutoCopyCapture NOTIFY autoCopyCaptureChanged)
    Q_PROPERTY(bool startWithSystem READ startWithSystem WRITE setStartWithSystem NOTIFY startWithSystemChanged)

    // Weather Location
    Q_PROPERTY(double weatherLatitude READ weatherLatitude WRITE setWeatherLatitude NOTIFY weatherLatitudeChanged)
    Q_PROPERTY(double weatherLongitude READ weatherLongitude WRITE setWeatherLongitude NOTIFY weatherLongitudeChanged)

    // Dashboard Tabs
    Q_PROPERTY(bool enableMedia READ enableMedia WRITE setEnableMedia NOTIFY enableMediaChanged)
    Q_PROPERTY(bool enableSearch READ enableSearch WRITE setEnableSearch NOTIFY enableSearchChanged)
    Q_PROPERTY(bool enableNotes READ enableNotes WRITE setEnableNotes NOTIFY enableNotesChanged)
    Q_PROPERTY(bool enableCapture READ enableCapture WRITE setEnableCapture NOTIFY enableCaptureChanged)
    Q_PROPERTY(bool enableCameras READ enableCameras WRITE setEnableCameras NOTIFY enableCamerasChanged)
    Q_PROPERTY(bool enableHydration READ enableHydration WRITE setEnableHydration NOTIFY enableHydrationChanged)

    // Bespoke Integrations (Advanced)
    Q_PROPERTY(bool enableITSM READ enableITSM WRITE setEnableITSM NOTIFY enableITSMChanged)
    Q_PROPERTY(bool enableIoT READ enableIoT WRITE setEnableIoT NOTIFY enableIoTChanged)
    Q_PROPERTY(bool enableSolar READ enableSolar WRITE setEnableSolar NOTIFY enableSolarChanged)
    Q_PROPERTY(bool enableWorklog READ enableWorklog WRITE setEnableWorklog NOTIFY enableWorklogChanged)
    Q_PROPERTY(QString envFilePath READ envFilePath CONSTANT)

public:
    explicit ConfigManager(QObject *parent = nullptr);

    QStringList availableMonitors() const;

    QString targetMonitor() const { return m_targetMonitor; }
    void setTargetMonitor(const QString &monitorName);

    int horizontalOffset() const noexcept { return m_horizontalOffset; }
    void setHorizontalOffset(int offset);

    int topMargin() const noexcept { return m_topMargin; }
    void setTopMargin(int margin);

    int posX() const noexcept { return m_posX; }
    int posY() const noexcept { return m_posY; }
    bool hasCustomPosition() const noexcept { return m_posX >= 0 && m_posY >= 0; }
    Q_INVOKABLE void setAbsolutePosition(int x, int y);
    Q_INVOKABLE void setMonitorAndPosition(const QString &monitorName, int x, int y);

    int collapseDelayMs() const noexcept { return m_collapseDelayMs; }
    void setCollapseDelayMs(int delayMs);

    bool autoHideFullscreen() const noexcept { return m_autoHideFullscreen; }
    void setAutoHideFullscreen(bool enabled);

    bool clipboardPaused() const noexcept { return m_clipboardPaused; }
    void setClipboardPaused(bool paused);

    QString screenshotsDir() const { return m_screenshotsDir; }
    void setScreenshotsDir(const QString &path);
    Q_INVOKABLE void setScreenshotsDirFromUrl(const QUrl &url);
    Q_INVOKABLE QString urlToLocalPath(const QUrl &url) const;

    bool autoCopyCapture() const noexcept { return m_autoCopyCapture; }
    void setAutoCopyCapture(bool enabled);

    bool startWithSystem() const;
    void setStartWithSystem(bool enabled);

    double weatherLatitude() const noexcept { return m_weatherLatitude; }
    void setWeatherLatitude(double latitude);

    double weatherLongitude() const noexcept { return m_weatherLongitude; }
    void setWeatherLongitude(double longitude);

    bool enableMedia() const noexcept { return m_enableMedia; }
    void setEnableMedia(bool enabled);

    bool enableSearch() const noexcept { return m_enableSearch; }
    void setEnableSearch(bool enabled);

    bool enableNotes() const noexcept { return m_enableNotes; }
    void setEnableNotes(bool enabled);

    bool enableCapture() const noexcept { return m_enableCapture; }
    void setEnableCapture(bool enabled);

    bool enableCameras() const noexcept { return m_enableCameras; }
    void setEnableCameras(bool enabled);

    bool enableHydration() const noexcept { return m_enableHydration; }
    void setEnableHydration(bool enabled);

    bool enableITSM() const noexcept { return m_enableITSM; }
    void setEnableITSM(bool enabled);

    bool enableIoT() const noexcept { return m_enableIoT; }
    void setEnableIoT(bool enabled);

    bool enableSolar() const noexcept { return m_enableSolar; }
    void setEnableSolar(bool enabled);

    bool enableWorklog() const noexcept { return m_enableWorklog; }
    void setEnableWorklog(bool enabled);

    QString envFilePath() const;
    Q_INVOKABLE QString envValue(const QString &key, const QString &fallback = QString()) const;
    Q_INVOKABLE bool saveIntegrationEnv(const QVariantMap &entries);
    Q_INVOKABLE void reloadEnv();
    Q_INVOKABLE bool ensureEnvTemplateExists() const;

Q_SIGNALS:
    void availableMonitorsChanged();
    void targetMonitorChanged(const QString &monitorName);
    void horizontalOffsetChanged(int offset);
    void topMarginChanged(int margin);
    void positionChanged(int x, int y);
    void collapseDelayMsChanged(int delayMs);
    void autoHideFullscreenChanged(bool enabled);
    void clipboardPausedChanged(bool paused);
    void screenshotsDirChanged(const QString &path);
    void autoCopyCaptureChanged(bool enabled);
    void startWithSystemChanged(bool enabled);
    void weatherLatitudeChanged(double latitude);
    void weatherLongitudeChanged(double longitude);
    void weatherCoordinatesChanged(double latitude, double longitude);
    void enableMediaChanged(bool enabled);
    void enableSearchChanged(bool enabled);
    void enableNotesChanged(bool enabled);
    void enableCaptureChanged(bool enabled);
    void enableCamerasChanged(bool enabled);
    void enableHydrationChanged(bool enabled);
    void enableITSMChanged(bool enabled);
    void enableIoTChanged(bool enabled);
    void enableSolarChanged(bool enabled);
    void enableWorklogChanged(bool enabled);
    void envConfigChanged();

private:
    void loadDotEnv();
    bool loadBoolFeatureFlag(const QString &settingsKey, const QStringList &envKeys) const;
    void setBoolSetting(bool &member, bool enabled, const QString &settingsKey, void (ConfigManager::*signal)(bool));
    bool clearCustomPosition();
    QString detectDefaultUltrawideMonitor() const;
    QString userAutostartPath() const;
    QString sourceDesktopEntryPath() const;

    QSettings m_settings;
    QHash<QString, QString> m_envVars;
    QString m_targetMonitor;
    int m_horizontalOffset{0};
    int m_topMargin{0};
    int m_posX{-1};
    int m_posY{-1};
    int m_collapseDelayMs{220};
    bool m_autoHideFullscreen{true};
    bool m_clipboardPaused{false};
    QString m_screenshotsDir;
    bool m_autoCopyCapture{true};
    double m_weatherLatitude{-27.82};
    double m_weatherLongitude{152.96};
    bool m_enableMedia{true};
    bool m_enableSearch{true};
    bool m_enableNotes{true};
    bool m_enableCapture{true};
    bool m_enableCameras{true};
    bool m_enableHydration{true};
    bool m_enableITSM{false};
    bool m_enableIoT{false};
    bool m_enableSolar{false};
    bool m_enableWorklog{false};
};

} // namespace catchypills::app
