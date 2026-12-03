// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include <time.h>

extern "C" {
#include <libavcodec/avcodec.h>
}

#include <QtCore/QDir>
#include <QtCore/QScopedPointer>
#include <QtCore/QTimer>
#include <QtGui/QCursor>
#include <QtGui/QDesktopServices>
#include <QtGui/QFont>
#include <QtGui/QGuiApplication>
#include <QtGui/QScreen>
#include <QtQml/QQmlEngine>
#include <QtQml/QtQml>
#include <QtQuick/QQuickWindow>
#include <QtQuickControls2/QQuickStyle>
#include <QtWebView/QtWebView>

#if defined(Q_OS_ANDROID)
    #include <QtCore/QJniObject>
#endif

#include <core/resource/storage_plugin_factory.h>
#include <core/resource_management/resource_pool.h>
#include <core/storage/file_storage/qtfile_storage_resource.h>
#include <mobile_client/mobile_client_settings.h>
#include <mobile_client/mobile_client_startup_parameters.h>
#include <mobile_client/mobile_client_ui_controller.h>
#include <mobile_client/mobile_client_uri_handler.h>
#include <nx/branding.h>
#include <nx/build_info.h>
#include <nx/cloud/db/api/oauth_data.h>
#include <nx/kit/output_redirector.h>
#include <nx/media/decoder_registrar.h>
#include <nx/media/ffmpeg/hw_video_api.h>
#include <nx/media/media_fwd.h>
#include <nx/media/video_decoder_registry.h>
#include <nx/network/http/log/har.h>
#include <nx/network/system_socket.h>
#include <nx/utils/crash_dump/systemexcept.h>
#include <nx/utils/debug.h>
#include <nx/utils/ios_device_info.h>
#include <nx/utils/log/log.h>
#include <nx/utils/log/log_initializer.h>
#include <nx/utils/rlimit.h>
#include <nx/utils/timer_manager.h>
#include <nx/utils/url.h>
#include <nx/vms/client/core/cloud_features/cloud_feature_watcher.h>
#include <nx/vms/client/core/cross_system/cloud_cross_system_manager.h>
#include <nx/vms/client/core/network/cloud_auth_data.h>
#include <nx/vms/client/core/network/cloud_status_watcher.h>
#include <nx/vms/client/core/settings/client_core_settings.h>
#include <nx/vms/client/core/system_context.h>
#include <nx/vms/client/core/testkit/http_server.h>
#include <nx/vms/client/core/testkit/testkit.h>
#include <nx/vms/client/core/utils/font_loader.h>
#include <nx/vms/client/mobile/application_context.h>
#include <nx/vms/client/mobile/push_notification/push_notification_image_provider.h>
#include <nx/vms/client/mobile/session/session_manager.h>
#include <nx/vms/client/mobile/window_context.h>
#include <nx/vms/statistics/crashpad.h>
#include <ui/window_utils.h>
#include <utils/common/waiting_for_qthread_to_empty_event_queue.h>
#include <utils/intent_listener_android.h>

#include "ini.h"

using namespace nx::vms::client;
using namespace nx::mobile_client;
using namespace std::chrono;
using namespace nx::media;

QString getTargetFontFamiliy(const QString& defaultFontName, const QString& applicationLocaleCode)
{
    if (!nx::build_info::isAndroid())
        return defaultFontName;

    // In Android Qt chooses a fallback font for some languages according to the value of
    // `QLocale::system()`. As we can have situations when the system locale differs from the
    // mobile client locale, we need to explicitly set a font which supports the correct character
    // set.

    struct FontData
    {
        QString fontLanguageCode;
        QFontDatabase::WritingSystem writingSystem;
        QString fallbackFontFamily;
    };

    static const std::unordered_map<QString, FontData> sLocaleCodeToFontData = {
        {"ja_JP", {"JP", QFontDatabase::Japanese, "Noto Sans CJK JP"}},
        {"zh_CN", {"TC", QFontDatabase::TraditionalChinese, "Noto Sans CJK TC"}},
        {"zh_TW", {"SC", QFontDatabase::SimplifiedChinese, "Noto Sans CJK SC"}},
        {"ko_KR", {"KR", QFontDatabase::Korean, "Noto Sans CJK KR"}}};

    const auto it = sLocaleCodeToFontData.find(applicationLocaleCode);
    if (it == sLocaleCodeToFontData.end())
        return defaultFontName;

    const auto systemLocale = QLocale::system();
    const QLocale appLocale(applicationLocaleCode);
    if (systemLocale.language() == appLocale.language()
        && systemLocale.territory() == appLocale.territory())
    {
        // Fallback fonts are applied correctly.
        return defaultFontName;
    }

    QString result = defaultFontName;
    const auto families = QFontDatabase::families(it->second.writingSystem);

    for (const auto& family: families)
    {
        if (family == it->second.fallbackFontFamily)
            return family; //< We found the fallback font.

        if (family.startsWith("Noto") && family.endsWith(it->second.fontLanguageCode))
            result = family; //< We're OK with any standard language-related "Noto" font.
    }

    return result;
}

int runUi(QGuiApplication* application)
{
    QString fontsDir = QDir(qApp->applicationDirPath()).absoluteFilePath("fonts");
    if (nx::build_info::isAndroid())
        fontsDir = "assets:/fonts";

    nx::vms::client::core::FontLoader::loadFonts(fontsDir);
    const auto targetFont = QFont(getTargetFontFamiliy("Roboto",
        nx::vms::client::core::appContext()->coreSettings()->locale()));
    QGuiApplication::setFont(targetFont);

    QSize maxFfmpegResolution = qnSettings->maxFfmpegResolution();
    QSize maxFfmpegHevcResolution = maxFfmpegResolution;

    if (maxFfmpegResolution.isEmpty())
    {
        // Use platform-dependent defaults.
        if (nx::build_info::isArm() && !nx::build_info::isMacOsX())
        {
            if (nx::build_info::isIos())
            {
                // Since in iOS we may turn hardware decoding on/off we set maximum reasonable
                // resolution here.
                static const QSize kDci4kResolution(4096, 2160);
                maxFfmpegResolution = kDci4kResolution;
                maxFfmpegHevcResolution = kDci4kResolution;
            }
            else
            {
                maxFfmpegResolution = QSize(1920, 1088);
                maxFfmpegHevcResolution = QSize(800, 600);
            }
        }
    }

    QMap<int, QSize> maxFfmpegResolutions;
    maxFfmpegResolutions[(int) AV_CODEC_ID_NONE] = maxFfmpegResolution;
    maxFfmpegResolutions[(int) AV_CODEC_ID_H265] = maxFfmpegHevcResolution;

    // When parallel decoding is enabled, try to use as many HW decoders as the device supports.
    // The limit defaults to unlimited (0 in settings), but can be overridden in Developer Settings
    // for debugging. The system falls back to SW automatically when codec slots are exhausted.
    int hardwareDecodersCount = 1;
    if (qnSettings->useMaxHardwareDecodersCount())
    {
        const int devLimit = qnSettings->maxHardwareDecodersCount();
        // std::numeric_limits<int>::max() matches VideoDecoderRegistry::addPlugin default,
        // meaning no practical limit on concurrent HW decoders.
        hardwareDecodersCount = (devLimit > 0) ? devLimit : std::numeric_limits<int>::max();
    }
    nx::media::DecoderRegistrar::registerDecoders(maxFfmpegResolutions, hardwareDecodersCount);

    #if defined(Q_OS_ANDROID)
        QUrl initialIntentData = getInitialIntentData();
        if (initialIntentData.isValid())
            QDesktopServices::openUrl(initialIntentData);

        // Deferred, since the flag must be set from inside exec(), when quit() already works.
        QTimer::singleShot(0,
            []
            {
                QJniObject::callStaticMethod<void>(
                    "com/nxvms/mobile/QnActivity", "setNativeEventLoopStarted");
            });
    #endif

    return application->exec();
}

int runApplication(QGuiApplication* application)
{
    int result = runUi(application);
    return result;
}

class TcpLogWriterOut : public nx::log::AbstractWriter
{
public:
    TcpLogWriterOut(const nx::network::SocketAddress& targetAddress) :
        m_targetAddress(targetAddress)
    {
    }

    virtual void write(nx::log::Level /*level*/, const QString& message) override
    {
        constexpr milliseconds kTimeout = seconds(3);
        if (!m_tcpSock)
        {
            m_tcpSock = std::make_unique<nx::network::TCPSocket>();
            auto ipV4Address = m_targetAddress.address.ipV4();
            if (!ipV4Address)
                return; //< Can't connect to non IPv4 address.
            if (!m_tcpSock->connect(
                nx::network::SocketAddress(*ipV4Address, m_targetAddress.port), kTimeout))
            {
                m_tcpSock.reset();
                return;
            }
            m_tcpSock->setSendTimeout(kTimeout);
        }
        QByteArray data = message.toUtf8();
        data.append('\n');
        if (m_tcpSock->send(data.data(), data.size()) < 1)
            m_tcpSock.reset(); //< Reconnect.
    }
private:
    std::unique_ptr<nx::network::AbstractStreamSocket> m_tcpSock;
    nx::network::SocketAddress m_targetAddress;
};

bool initLogFromConfigFile()
{
    static const QString kLogConfig("mobile_client_log");

    const QDir iniFilesDir(nx::kit::IniConfig::iniFilesDir());
    const QString logConfigFile(iniFilesDir.absoluteFilePath(kLogConfig + ".ini"));

    if (!QFileInfo(logConfigFile).exists())
        return false;

    NX_INFO(NX_SCOPE_TAG, "Log is initialized from the %1", logConfigFile);
    NX_INFO(NX_SCOPE_TAG, "Log options from settings are ignored!");

    return nx::log::initializeFromConfigFile(
        logConfigFile,
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/log",
        /*applicationName*/ "mobile_client",
        qApp->applicationFilePath());
}

void initLogFromStartupParams(const QString& logLevel)
{
    nx::log::Settings logSettings;
    logSettings.loggers.resize(1);
    logSettings.loggers.front().level.parse(logLevel);
    if (*ini().logLevel)
        logSettings.loggers.front().level.parse(QString::fromUtf8(ini().logLevel));

    logSettings.loggers.front().maxFileSizeB = 10 * 1024 * 1024;
    logSettings.loggers.front().maxVolumeSizeB = 50 * 1024 * 1024;
    logSettings.loggers.front().logBaseName = *ini().logFile
        ? QString::fromUtf8(ini().logFile)
        : nx::build_info::isAndroid()
            ? "-"
            : (QString::fromUtf8(nx::kit::IniConfig::iniFilesDir()) + "mobile_client");

    std::unique_ptr<nx::log::AbstractWriter> logWriter;

    const QString tcpLogAddress(QLatin1String(ini().tcpLogAddress));
    if (!tcpLogAddress.isEmpty())
    {
        auto params = tcpLogAddress.split(':');
        auto address = params[0];
        int port = 7001;
        if (params.size() >= 2)
            port = params[1].toInt();
        logWriter = std::make_unique<TcpLogWriterOut>(nx::network::SocketAddress(address, port));
    }

    nx::log::setMainLogger(
        nx::log::buildLogger(
            logSettings,
            /*applicationName*/ "mobile_client",
            QString(),
            std::set<nx::log::Filter>(),
            std::move(logWriter)));
}

bool initializeLogging(const QnMobileClientStartupParameters& startupParameters)
{
    if (initLogFromConfigFile())
        return true;

    if (!ini().enableLog)
        return false;

    initLogFromStartupParams(startupParameters.logLevel);
    return true;
}

static void initializeNetworkLogging()
{
    if (QString harFile = nx::mobile_client::ini().harFile; !harFile.isEmpty())
    {
        const auto fileName = nx::utils::debug::formatFileName(
            harFile,
            QDir(nx::kit::IniConfig::iniFilesDir()));
        nx::network::http::Har::instance()->setFileName(fileName);
        NX_INFO(NX_SCOPE_TAG, "HAR logging is enabled: %1", fileName);
    }
}

void processStartupParams(const QnMobileClientStartupParameters& startupParameters)
{
    if (startupParameters.url.isValid())
        NX_DEBUG(NX_SCOPE_TAG, "--url: %1", nx::utils::url::hidePassword(startupParameters.url));

    const auto authData = core::appContext()->coreSettings()->cloudAuthData();
    if (!authData.empty())
    {
        core::appContext()->cloudStatusWatcher()->setAuthData(
            authData,
            core::CloudStatusWatcher::AuthMode::initial);
    }

    if (!startupParameters.windowGeometry.isNull())
    {
        nx::vms::client::mobile::appContext()->mainWindowContext()->mainWindow()->setGeometry(
            startupParameters.windowGeometry);
    }
}

int MOBILE_CLIENT_EXPORT main(int argc, char *argv[])
{
    // Set up application parameters so that QSettings know where to look for settings.
    // Also QStandardPaths uses these parameters to determine writable locations.
    QGuiApplication::setOrganizationName(nx::branding::company());
    QGuiApplication::setApplicationName(nx::branding::mobileClientInternalName());
    QGuiApplication::setApplicationDisplayName(nx::branding::mobileClientDisplayName());
    QGuiApplication::setApplicationVersion(nx::build_info::mobileClientVersion());

    Q_INIT_RESOURCE(mobile_client_library);

    QQuickStyle::setStyle("Basic");

    // Apparently Android IPC consumes a fair amout of file descriptors (e.g. when working with
    // MediaCodec for HW video decoding) and garbage collection of these descriptors/objects
    // is not very fast. So, we need to increase the limit to avoid "Too many open files" errors.
    nx::utils::rlimit::setMaxFileDescriptors(nx::build_info::isAndroid() ? 4096 : 1024);

    nx::kit::OutputRedirector::ensureOutputRedirection();

    // TODO: #muskov Introduce a convenient cross-platform entity for crash handlers.
    #if defined(Q_OS_WIN)
        AllowSetForegroundWindow(ASFW_ANY);
        win32_exception::installGlobalUnhandledExceptionHandler();
    #endif

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // Prevent Qt from using "webengine" on macOS by default, make it closer to iOS.
    if (nx::build_info::isMacOsX())
        qputenv("QT_WEBVIEW_PLUGIN", "native");

    // Qt's default threaded render loop can intermittently cause prolonged locks of the GUI
    // thread on the Linux build (used for functional testing), freezing the whole client. The
    // desktop client applies the same workaround. Skip if already configured externally.
    if (nx::build_info::isLinux() && qgetenv("QSG_RENDER_LOOP").isEmpty())
        qputenv("QSG_RENDER_LOOP", "basic");

    // The incremental QML garbage collector (the default since Qt 6.8) can miss objects created
    // while a collection cycle is paused mid-marking, e.g. during a screen creation, and free
    // their storage while they are alive: declared functions become undefined and var properties
    // lose their values. A zero time limit makes every collection run to completion at once, as
    // it was before Qt 6.8. Possibly related bug report - QTBUG-148459.
    qputenv("QV4_GC_TIMELIMIT", "0");

    QtWebView::initialize();
    QGuiApplication application(argc, argv);

    if (nx::build_info::isAndroid())
    {
        // Clear the clipboard to avoid warning in Android 12. Despite some issues were fixed in
        // Qt 5.15 code base, for some reasons we still have this issue even if our code does not
        // contain any clipboard access operations. This code workarounds it. Also see QTBUG-98412.
        qApp->clipboard()->clear();
    }

    auto settings = std::make_unique<QnMobileClientSettings>();

    // Set required graphics API for HW video decoding.
    if (nx::build_info::isAndroid())
    {
        const auto graphicsApi = settings->videoRenderingApi().toLower();
        QQuickWindow::setGraphicsApi(
            graphicsApi == "vulkan"
                ? QSGRendererInterface::Vulkan
                : QSGRendererInterface::OpenGL);
        if (graphicsApi.contains("legacy"))
            nx::media::VideoApiRegistry::enableLegacyMediaCodec();
    }
    else if (nx::build_info::isIos())
    {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Metal);
    }

    QnMobileClientStartupParameters startupParams(application);

    ini().reload();
    bool loggingIsInitialized = initializeLogging(startupParams);
    initializeNetworkLogging(); //< Should be initialized before ApplicationContext.

    const auto context = std::make_unique<mobile::ApplicationContext>(
        startupParams, std::move(settings), mobile::ApplicationContext::Mode::mobileClient);

    if (!loggingIsInitialized)
    {
        const auto level = nx::log::levelFromString(qnSettings->logLevel());
        if (level != nx::log::mainLogger()->defaultLevel())
            nx::log::mainLogger()->setDefaultLevel(level);
    }

    qnSettings->setStartupParameters(startupParams);
    processStartupParams(startupParams);

    using Feature = nx::vms::client::core::CloudFeature;
    const auto featureWatcher = context->cloudFeatureWatcher();

    const bool enabledFromCloud = featureWatcher->hasFeature(Feature::vmsClientCrashReporting);
    const bool forcedByUser = context->clientSettings()->crashReportingEnabled();
    const bool enableCrashReporting = enabledFromCloud || forcedByUser;
    NX_DEBUG(
        nx::log::Tag(QString("main()")),
        "Enable crash reporting: %1, forced by user: %2, enabled from cloud: %3",
        enableCrashReporting, forcedByUser, enabledFromCloud);
    nx::vms::statistics::initCrashpad(enableCrashReporting, nx::build_info::mobileClientVersion());

    context->storagePluginFactory()->registerStoragePlugin(
        QLatin1String("file"), QnQtFileStorageResource::instance, true);

    #if defined(Q_OS_ANDROID)
        registerIntentListener();
    #endif

    std::unique_ptr<nx::vms::client::core::testkit::HttpServer> testkitServer;
    if (const int port = ini().clientWebServerPort; port > 0)
    {
        nx::vms::client::core::testkit::TestKit::setup();
        testkitServer = std::make_unique<nx::vms::client::core::testkit::HttpServer>(port);
    }

    const int result = runApplication(&application);

    // TODO: Move all the code above in mobile application context destructor with correct
    // deinitialization order.
    context->qmlEngine()->removeImageProvider("thumbnail");
    context->qmlEngine()->removeImageProvider(
        mobile::PushNotificationImageProvider::id);
    context->resetEngine();

    const auto deinitializationStartTime = steady_clock::now();

    // A workaround to ensure no cross-system connections are made after subsequent stopAll call.
    if (auto csw = context->cloudStatusWatcher())
        csw->suppressCloudInteraction({});
    if (auto ccsm = context->cloudCrossSystemManager())
        ccsm->resetCloudSystems(/*enableCloudSystems*/ false);

    // Stop all long runnables before destroying application context.
    context->stopAll();

    // Wait while deleteLater objects will be freed
    WaitingForQThreadToEmptyEventQueue waitingForObjectsToBeFreed(QThread::currentThread(), 3);
    waitingForObjectsToBeFreed.join();

    NX_ASSERT(duration_cast<seconds>(steady_clock::now() - deinitializationStartTime) < seconds(4),
        "Application deinitialization takes too long which is inacceptable in iOS");

    return result;
}
