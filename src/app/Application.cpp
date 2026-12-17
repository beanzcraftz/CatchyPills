#include "Application.hpp"

#include "ConfigManager.hpp"
#include "core/DaemonClient.hpp"
#include "modules/capture/CaptureCoordinator.hpp"
#include "modules/ha/HAWebSocketClient.hpp"
#include "modules/hydration/HydrationController.hpp"
#include "modules/iot/IoTController.hpp"
#include "modules/itsm/ITSMController.hpp"
#include "modules/media/MprisController.hpp"
#include "modules/notes/NotesModel.hpp"
#include "modules/peripheral/PeripheralController.hpp"
#include "modules/shortcut/ShortcutController.hpp"
#include "modules/solar/SolarController.hpp"
#include "modules/sysmon/SysMonController.hpp"
#include "modules/weather/WeatherController.hpp"
#include "modules/worklog/WorklogController.hpp"
#include "wayland/LayerSurfaceController.hpp"

#include <QAction>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QPainter>
#include <QPixmap>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickWindow>
#include <QScreen>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

namespace catchypills::app {

namespace {

class HaNetworkAccessManager : public QNetworkAccessManager
{
public:
    explicit HaNetworkAccessManager(const QString &token, QObject *parent = nullptr)
        : QNetworkAccessManager(parent), m_token(token) {}

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *outgoingData = nullptr) override
    {
        QNetworkRequest req = request;
        if (!m_token.isEmpty() && req.url().toString().contains(QLatin1String(":8123"))) {
            if (!req.hasRawHeader("Authorization")) {
                req.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(m_token).toUtf8());
            }
        }
        return QNetworkAccessManager::createRequest(op, req, outgoingData);
    }

private:
    QString m_token;
};

class HaNetworkAccessManagerFactory : public QQmlNetworkAccessManagerFactory
{
public:
    explicit HaNetworkAccessManagerFactory(const ConfigManager *config)
        : m_config(config) {}

    QNetworkAccessManager *create(QObject *parent) override
    {
        QString token;
        if (m_config) {
            token = m_config->envValue(QStringLiteral("IOT_API_KEY")).trimmed();
        }
        if (token.isEmpty()) {
            token = QString::fromUtf8(qgetenv("IOT_API_KEY")).trimmed();
        }
        return new HaNetworkAccessManager(token, parent);
    }

private:
    const ConfigManager *m_config{nullptr};
};

} // namespace

namespace {
QIcon makePillTrayIcon()
{
    QIcon themed = QIcon::fromTheme(QStringLiteral("catchypills"));
    if (!themed.isNull()) {
        return themed;
    }

    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(QStringLiteral("#38bdf8")), 3));
    p.setBrush(QColor(QStringLiteral("#0f172a")));
    p.drawRoundedRect(6, 20, 52, 24, 12, 12);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(QStringLiteral("#38bdf8")));
    p.drawEllipse(16, 27, 10, 10);
    return QIcon(pm);
}
} // namespace

Application::Application(QObject *parent)
    : QObject(parent)
{
}

Application::~Application()
{
    delete m_settingsWindow;
    delete m_trayMenu;
}

bool Application::initialize(const QString &ipcServerName)
{
    setupSingleInstanceServer(ipcServerName);
    m_configManager = new ConfigManager(this);
    m_imageProvider = new capture::CaptureImageProvider();
    m_daemonClient = new core::DaemonClient(this);
    m_haClient = new ha::HAWebSocketClient(m_configManager, this);
    m_hydrationController = new hydration::HydrationController(this);
    m_iotController = new iot::IoTController(m_configManager, this);
    m_itsmController = new itsm::ITSMController(this);
    m_mprisController = new media::MprisController(this);
    m_notesModel = new notes::NotesModel(this);
    m_peripheralController = new peripheral::PeripheralController(this);
    m_shortcutController = new shortcut::ShortcutController(this);
    connect(m_shortcutController, &shortcut::ShortcutController::toggleVisibility,
            this, &Application::toggleVisibility);
    m_solarController = new solar::SolarController(m_configManager, this);
    m_sysMonController = new sysmon::SysMonController(this);
    m_weatherController = new weather::WeatherController(m_configManager, this);
    m_worklogController = new worklog::WorklogController(m_configManager, this);
    m_captureCoordinator = new capture::CaptureCoordinator(m_imageProvider, this);
    m_islandLayer = new wayland::LayerSurfaceController(nullptr, this);
    m_overlayLayer = new wayland::LayerSurfaceController(nullptr, this);
    m_engine = new QQmlApplicationEngine(this);
    m_engine->setNetworkAccessManagerFactory(new HaNetworkAccessManagerFactory(m_configManager));

    m_captureCoordinator->setOutputDirectory(m_configManager->screenshotsDir());
    m_captureCoordinator->setAutoCopyEnabled(m_configManager->autoCopyCapture());
    m_weatherController->setCoordinates(m_configManager->weatherLatitude(),
                                        m_configManager->weatherLongitude());
    m_solarController->setWebSocketManaged(true);
    m_weatherController->setWebSocketManaged(true);
    connect(m_haClient, &ha::HAWebSocketClient::entityStateUpdated,
            m_solarController, &solar::SolarController::handleEntityUpdate);
    connect(m_haClient, &ha::HAWebSocketClient::entityStateUpdated,
            m_weatherController, &weather::WeatherController::handleEntityUpdate);
    connect(m_haClient, &ha::HAWebSocketClient::entityStateUpdated,
            m_iotController, &iot::IoTController::handleEntityUpdate);

    m_solarController->setEnabled(m_configManager->enableSolar());
    m_worklogController->setEnabled(m_configManager->enableWorklog());

    connect(m_configManager, &ConfigManager::screenshotsDirChanged,
            m_captureCoordinator, &capture::CaptureCoordinator::setOutputDirectory);
    connect(m_configManager, &ConfigManager::autoCopyCaptureChanged,
            m_captureCoordinator, &capture::CaptureCoordinator::setAutoCopyEnabled);
    connect(m_configManager, &ConfigManager::clipboardPausedChanged,
            m_daemonClient, &core::DaemonClient::setClipboardPaused);
    connect(m_configManager, &ConfigManager::weatherCoordinatesChanged,
            m_weatherController, &weather::WeatherController::setCoordinates);
    connect(m_configManager, &ConfigManager::enableSolarChanged,
            m_solarController, &solar::SolarController::setEnabled);
    connect(m_configManager, &ConfigManager::enableWorklogChanged,
            m_worklogController, &worklog::WorklogController::setEnabled);
    connect(m_configManager, &ConfigManager::envConfigChanged,
            this, [this]() {
                if (m_iotController) {
                    m_iotController->reloadConfig();
                }
                if (m_solarController) {
                    m_solarController->reloadConfig();
                }
                if (m_worklogController) {
                    m_worklogController->reloadConfig();
                }
                if (m_haClient) {
                    m_haClient->reloadConfig();
                }
            });

    connect(m_configManager, &ConfigManager::targetMonitorChanged,
            this, &Application::applyDisplaySettings);
    connect(m_configManager, &ConfigManager::horizontalOffsetChanged,
            this, &Application::applyDisplaySettings);
    connect(m_configManager, &ConfigManager::topMarginChanged,
            this, &Application::applyDisplaySettings);
    connect(m_configManager, &ConfigManager::positionChanged,
            this, &Application::applyDisplaySettings);
    connect(m_configManager, &ConfigManager::autoHideFullscreenChanged,
            this, &Application::applyDisplaySettings);

    m_engine->addImageProvider(QStringLiteral("capture"), m_imageProvider);
    m_engine->rootContext()->setContextProperty(QStringLiteral("appController"), this);
    m_engine->rootContext()->setContextProperty(QStringLiteral("configManager"), m_configManager);
    m_engine->rootContext()->setContextProperty(QStringLiteral("daemonClient"), m_daemonClient);
    m_engine->rootContext()->setContextProperty(QStringLiteral("haClient"), m_haClient);
    m_engine->rootContext()->setContextProperty(QStringLiteral("hydrationController"), m_hydrationController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("iotController"), m_iotController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("itsmController"), m_itsmController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("mprisController"), m_mprisController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("notesModel"), m_notesModel);
    m_engine->rootContext()->setContextProperty(QStringLiteral("peripheralController"), m_peripheralController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("shortcutController"), m_shortcutController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("solarController"), m_solarController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("sysMonController"), m_sysMonController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("weatherController"), m_weatherController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("worklogController"), m_worklogController);
    m_engine->rootContext()->setContextProperty(QStringLiteral("captureCoordinator"), m_captureCoordinator);
    m_engine->rootContext()->setContextProperty(QStringLiteral("layerController"), m_islandLayer);
    m_engine->rootContext()->setContextProperty(QStringLiteral("overlayLayerController"), m_overlayLayer);

    connect(m_engine,
            &QQmlApplicationEngine::objectCreationFailed,
            this,
            []() { QCoreApplication::exit(-1); },
            Qt::QueuedConnection);

    // Non-blocking D-Bus watcher: recovers seamlessly if systemd restarts catchypillsd.
    setupDaemonWatcher();

    // 1. Load primary top-anchored Dynamic Island window.
    m_engine->loadFromModule("CatchyPills", "IslandWindow");
    if (m_engine->rootObjects().isEmpty()) {
        return false;
    }

    m_islandWindow = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
    if (!m_islandWindow) {
        return false;
    }

    m_islandLayer->setWindow(m_islandWindow);

    QScreen *preferredScreen = QGuiApplication::primaryScreen();
    const QString targetMonitor = m_configManager->targetMonitor();
    if (!targetMonitor.isEmpty()) {
        for (QScreen *screen : QGuiApplication::screens()) {
            if (screen && screen->name() == targetMonitor) {
                preferredScreen = screen;
                break;
            }
        }
    }

    // 2. Preload fullscreen CaptureOverlay on LayerOverlay.
    m_engine->loadFromModule("CatchyPills", "CaptureOverlay");
    if (m_engine->rootObjects().size() >= 2) {
        if (auto *overlayWindow = qobject_cast<QQuickWindow *>(m_engine->rootObjects().at(1))) {
            m_overlayLayer->setWindow(overlayWindow);
            m_overlayLayer->attachAsFullscreenOverlay(preferredScreen);
            connect(m_captureCoordinator,
                    &capture::CaptureCoordinator::regionOverlayRequested,
                    overlayWindow,
                    [this, overlayWindow]() {
                        m_overlayLayer->restoreFullscreenOverlay();
                        overlayWindow->show();
                        overlayWindow->raise();
                        overlayWindow->requestActivate();
                    });
            connect(m_captureCoordinator,
                    &capture::CaptureCoordinator::releaseOverlayRequested,
                    overlayWindow,
                    [this, overlayWindow]() {
                        if (overlayWindow->isVisible()) {
                            overlayWindow->hide();
                        }
                        if (m_overlayLayer) {
                            m_overlayLayer->restoreFullscreenOverlay();
                        }
                    });
        }
    }

    connect(m_captureCoordinator,
            &capture::CaptureCoordinator::saveDialogOpenChanged,
            this,
            [this](bool open) {
                if (m_islandLayer) {
                    if (open) {
                        m_islandLayer->setTemporaryDialogBehind(true);
                    } else {
                        m_islandLayer->setTemporaryDialogBehind(false);
                        applyDisplaySettings();
                    }
                }
            });

    // Bind zwlr_layer_shell_v1 and saved placement before mapping the surface.
    m_islandLayer->attachToLayerShell(preferredScreen);
    applyDisplaySettings();
    m_islandWindow->show();

    setupTrayIcon();
    probeDaemonAsync();
    m_haClient->start();
    return true;
}

QString Application::daemonStatusText() const
{
    return m_daemonOnline
        ? QStringLiteral("Daemon connected")
        : QStringLiteral("Daemon offline — reconnecting...");
}

void Application::openSettings()
{
    if (!m_engine) {
        return;
    }

    if (!m_settingsWindow) {
        QQmlComponent component(m_engine, QStringLiteral("CatchyPills"), QStringLiteral("SettingsWindow"));
        if (component.isError()) {
            qWarning("Failed to load SettingsWindow: %s", qPrintable(component.errorString()));
            return;
        }
        m_settingsWindow = qobject_cast<QQuickWindow *>(component.create(m_engine->rootContext()));
        if (!m_settingsWindow) {
            return;
        }
    }

    m_settingsWindow->show();
    m_settingsWindow->raise();
    m_settingsWindow->requestActivate();
}

void Application::openEnvFile()
{
    if (!m_configManager) {
        return;
    }
    m_configManager->ensureEnvTemplateExists();
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_configManager->envFilePath()));
}

void Application::toggleIslandVisible()
{
    Q_EMIT toggleVisibility();
}

void Application::toggle()
{
    Q_EMIT toggleVisibility();
}

void Application::openWebSearch(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    QUrl url(QStringLiteral("https://duckduckgo.com/"));
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("q"), trimmed);
    url.setQuery(params);
    QDesktopServices::openUrl(url);
}

void Application::applyDisplaySettings()
{
    if (!m_islandLayer || !m_configManager) {
        return;
    }
    if (m_configManager->hasCustomPosition()) {
        m_islandLayer->applyScreenAndLayer(
            m_configManager->targetMonitor(),
            m_configManager->autoHideFullscreen());
        m_islandLayer->setAbsolutePosition(
            m_configManager->posX(),
            m_configManager->posY());
    } else {
        m_islandLayer->applyDisplayPreferences(
            m_configManager->targetMonitor(),
            m_configManager->horizontalOffset(),
            m_configManager->topMargin(),
            m_configManager->autoHideFullscreen());
    }
}

void Application::setupTrayIcon()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    m_trayMenu = new QMenu();
    auto *toggleAction = m_trayMenu->addAction(QStringLiteral("Show / Hide Island"));
    connect(toggleAction, &QAction::triggered, this, &Application::toggleIslandVisible);

    auto *snipAction = m_trayMenu->addAction(QStringLiteral("Region Snip (Annotate)"));
    connect(snipAction, &QAction::triggered, m_captureCoordinator, [this]() {
        m_captureCoordinator->prepareRegionCapture(false);
    });

    m_trayMenu->addSeparator();

    m_pauseClipboardAction = m_trayMenu->addAction(QStringLiteral("Pause Clipboard Capture"));
    m_pauseClipboardAction->setCheckable(true);
    m_pauseClipboardAction->setChecked(m_configManager->clipboardPaused());
    connect(m_pauseClipboardAction, &QAction::toggled,
            m_configManager, &ConfigManager::setClipboardPaused);
    connect(m_configManager, &ConfigManager::clipboardPausedChanged,
            m_pauseClipboardAction, &QAction::setChecked);

    auto *settingsAction = m_trayMenu->addAction(QStringLiteral("Settings..."));
    connect(settingsAction, &QAction::triggered, this, &Application::openSettings);

    m_trayMenu->addSeparator();

    auto *quitAction = m_trayMenu->addAction(QStringLiteral("Quit CatchyPills"));
    connect(quitAction, &QAction::triggered, qApp, &QCoreApplication::quit);

    m_trayIcon = new QSystemTrayIcon(makePillTrayIcon(), this);
    m_trayIcon->setToolTip(QStringLiteral("CatchyPills — Dynamic Island & Capture Suite"));
    m_trayIcon->setContextMenu(m_trayMenu);
    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            toggleIslandVisible();
        }
    });
    m_trayIcon->show();
}

void Application::setupSingleInstanceServer(const QString &serverName)
{
    if (serverName.isEmpty()) {
        return;
    }

    QLocalServer::removeServer(serverName);
    m_instanceServer = new QLocalServer(this);
    if (!m_instanceServer->listen(serverName)) {
        qWarning("Failed to start single-instance IPC server '%s': %s",
                 qPrintable(serverName),
                 qPrintable(m_instanceServer->errorString()));
        return;
    }

    connect(m_instanceServer, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket *client = m_instanceServer->nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            client->readAll();
            client->disconnectFromServer();
            Q_EMIT showRequested();
        }
    });
}

void Application::setupDaemonWatcher()
{
    m_daemonWatcher = new QDBusServiceWatcher(
        QString::fromLatin1(kDaemonService),
        QDBusConnection::sessionBus(),
        QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
        this);

    connect(m_daemonWatcher, &QDBusServiceWatcher::serviceRegistered,
            this, &Application::onDaemonRegistered);
    connect(m_daemonWatcher, &QDBusServiceWatcher::serviceUnregistered,
            this, &Application::onDaemonUnregistered);

    // Periodic non-blocking Ping fallback with exponential backoff (3s -> 15s)
    // in case the daemon started or recovered without an active registration event.
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &Application::probeDaemonAsync);
}

void Application::syncDaemonPreferences()
{
    if (m_daemonClient && m_configManager) {
        m_daemonClient->setClipboardPaused(m_configManager->clipboardPaused());
        m_daemonClient->setItsmEnabled(false);
        m_daemonClient->refreshClips();
    }
}

void Application::onDaemonRegistered(const QString &serviceName)
{
    Q_UNUSED(serviceName)
    m_probeIntervalMs = 3000;
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    setDaemonOnline(true);
    syncDaemonPreferences();
}

void Application::onDaemonUnregistered(const QString &serviceName)
{
    Q_UNUSED(serviceName)
    setDaemonOnline(false);
    m_probeIntervalMs = 3000;
    if (m_reconnectTimer && !m_reconnectTimer->isActive()) {
        m_reconnectTimer->start(m_probeIntervalMs);
    }
}

void Application::probeDaemonAsync()
{
    // Strictly asynchronous D-Bus call so Wayland frame rendering never blocks.
    auto msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDaemonService),
        QString::fromLatin1(kDaemonPath),
        QString::fromLatin1(kDaemonIface),
        QStringLiteral("Ping"));

    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(msg), this);

    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QString> reply = *w;
        if (reply.isValid()) {
            const bool wasOffline = !m_daemonOnline;
            m_probeIntervalMs = 3000;
            setDaemonOnline(true);
            if (wasOffline) {
                syncDaemonPreferences();
            }
            return;
        }

        setDaemonOnline(false);
        if (m_reconnectTimer) {
            m_reconnectTimer->start(m_probeIntervalMs);
            m_probeIntervalMs = qMin(m_probeIntervalMs * 2, 15000);
        }
    });
}

void Application::setDaemonOnline(bool online)
{
    if (m_daemonOnline != online) {
        m_daemonOnline = online;
        Q_EMIT daemonOnlineChanged(m_daemonOnline);
    }
}

} // namespace catchypills::app
