#include "candidate-ui/candidate_controller.h"
#include "candidate-ui/candidate_geometry.h"
#include "contracts/contracts.h"
#include "contracts/session_bus.h"
#include "shared/gui_startup.h"
#include "shared/interface_language.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickView>
#include <QQmlContext>
#include <QQmlEngine>
#include <QScreen>
#include <QTimer>

#include <algorithm>

namespace {
QString emojiFontFamily(const QGuiApplication &app) {
    const QStringList installed = QFontDatabase().families();
    static const QStringList kPreferredEmojiFonts{
        QStringLiteral("Noto Color Emoji"),
        QStringLiteral("Twemoji"),
        QStringLiteral("Segoe UI Emoji"),
        QStringLiteral("Apple Color Emoji"),
        QStringLiteral("EmojiOne Color"),
        QStringLiteral("Noto Emoji"),
    };
    for (const auto &family : kPreferredEmojiFonts) {
        if (installed.contains(family, Qt::CaseInsensitive)) return family;
    }
    return app.font().family();
}

bool checkSyntheticCandidateGeometry() {
    const QRect leftScreen(-720, -120, 640, 480);
    const QPoint nativeCursor(-570, -30);
    const auto logicalCursor = modernime::logicalCursorPosition(nativeCursor, leftScreen.topLeft(), 1.5);
    const auto area = modernime::candidateWorkArea(leftScreen);
    const QSize popup(420, 220);
    const auto leftPosition = modernime::candidateWindowPosition(area, popup, logicalCursor, 20, 0);

    const auto narrowArea = modernime::candidateWorkArea(QRect(10, 20, 72, 120));
    const auto narrowPosition = modernime::candidateWindowPosition(narrowArea, narrowArea.size(), QPoint(78, 135), 20, 0);
    return modernime::nativeScreenGeometry(leftScreen, 1.5).contains(nativeCursor) &&
           logicalCursor == QPoint(-620, -60) && leftPosition == QPoint(-620, -20) &&
           area.contains(QRect(leftPosition, popup)) && narrowPosition == narrowArea.topLeft();
}

void smokeTestCandidateScroll(QGuiApplication &app, modernime::CandidateController &controller, QQuickItem &viewport,
                              modernime::CandidateSnapshot snapshot) {
    QTimer::singleShot(50, &app, [&app, &controller, &viewport, snapshot]() mutable {
        const auto scrollRange = viewport.property("contentHeight").toReal() - viewport.height();
        if (scrollRange < 40) {
            qWarning("Candidate smoke data did not overflow the viewport");
            app.exit(9);
            return;
        }
        viewport.setProperty("contentY", 35.0);
        snapshot.sequence++;
        snapshot.cursor_x++;
        controller.ShowSnapshot(QString::fromUtf8(modernime::serialize(snapshot)));
        QTimer::singleShot(50, &app, [&app, &controller, &viewport, snapshot]() mutable {
            if (viewport.property("contentY").toReal() != 35.0) {
                qWarning("A cursor-only update reset the scroll position");
                app.exit(10);
                return;
            }
            snapshot.sequence++;
            snapshot.selected = 8;
            snapshot.candidates.back().text = std::string(180, 'm');
            controller.ShowSnapshot(QString::fromUtf8(modernime::serialize(snapshot)));
            QTimer::singleShot(50, &app, [&app, &viewport] {
                const auto bottom = viewport.property("contentHeight").toReal() - viewport.height();
                app.exit(qAbs(viewport.property("contentY").toReal() - bottom) < 1.0 ? 0 : 11);
            });
        });
    });
}

bool candidateHeaderFits(const QQuickItem &root) {
    const auto item = [&root](const char *name) {
        return root.findChild<QQuickItem *>(QString::fromLatin1(name));
    };
    const auto *mode = item("modePill");
    const auto *preedit = item("preeditText");
    const auto *paging = item("paging");
    const auto *hint = item("inlineGuidance");
    if (!hint || !hint->isVisible()) hint = item("digitLine");
    if (!mode || !preedit || !paging || !hint || !preedit->isVisible() || !hint->isVisible()) return false;

    const auto bounds = [](const QQuickItem *field) {
        return field->mapRectToScene(field->boundingRect());
    };
    return !preedit->property("truncated").toBool() && !hint->property("truncated").toBool() &&
           bounds(mode).right() <= bounds(preedit).left() && bounds(preedit).right() <= bounds(paging).left() &&
           !bounds(hint).intersects(bounds(preedit)) && !bounds(hint).intersects(bounds(paging));
}

void smokeTestCandidateGeometry(QGuiApplication &app, modernime::CandidateController &controller, QQuickView &view,
                                QQuickItem &root, QScreen &screen) {
    const int compactHeight = view.height();
    const auto workArea = modernime::candidateWorkArea(screen.availableGeometry());
    const auto screenOrigin = screen.geometry().topLeft();
    const auto scale = std::max<qreal>(1.0, screen.devicePixelRatio());
    const QPoint cursor(workArea.right() - 50, workArea.bottom() - 20);
    const auto offset = cursor - screenOrigin;
    const auto nativeCursor = screenOrigin + QPoint(qRound(offset.x() * scale), qRound(offset.y() * scale));

    modernime::CandidateSnapshot snapshot;
    snapshot.producer_id = "smoke-geometry";
    snapshot.sequence = 1;
    snapshot.cursor_x = nativeCursor.x();
    snapshot.cursor_y = nativeCursor.y();
    snapshot.cursor_height = 20;
    snapshot.visible = true;
    snapshot.candidates.assign(1, {std::string(180, 'w'), {}, false, false});
    controller.ShowSnapshot(QString::fromUtf8(modernime::serialize(snapshot)));
    const auto horizontalWidth = qRound(root.width());
    if (horizontalWidth != std::min(1'280, workArea.width())) {
        app.exit(5);
        return;
    }

    QTimer::singleShot(50, &app, [&app, &controller, &view, &root, workArea, cursor, compactHeight, snapshot]() mutable {
        const QRect wrappedPopup(QPoint(controller.windowX(), controller.windowY()), view.size());
        if (wrappedPopup.height() <= compactHeight || !workArea.contains(wrappedPopup)) {
            qWarning("Long horizontal candidates did not wrap inside the work area");
            app.exit(8);
            return;
        }

        snapshot.sequence++;
        snapshot.layout = modernime::CandidateLayout::Vertical;
        modernime::PanelText labels;
        labels.setEnglish(modernime::prefersEnglishInterface());
        snapshot.mode = labels.modeBadge({modernime::InputMode::Auto, modernime::PinyinScheme::ShuangpinXiaohe,
                                          false, false, true, false, modernime::PunctuationMode::English});
        snapshot.preedit = "sha";
        snapshot.pages = 5;
        snapshot.digit_hint = labels.digitHint(true, true, {});
        snapshot.candidates.assign(9, {std::string(180, 'w'), {}, false, false});
        controller.ApplyConfig(2, QStringLiteral(R"({"protocol_version":1,"font_size":32,"theme":"starlight"})"));
        controller.ShowSnapshot(QString::fromUtf8(modernime::serialize(snapshot)));
        QTimer::singleShot(50, &app, [&app, &controller, &view, &root, workArea, cursor, snapshot] {
            const QRect popup(QPoint(controller.windowX(), controller.windowY()), view.size());
            auto *viewport = root.findChild<QQuickItem *>(QStringLiteral("candidateEntries"));
            if (!viewport || !view.isVisible() || popup.height() <= controller.candidateHeight() ||
                !workArea.contains(popup)) {
                app.exit(6);
                return;
            }
            const bool fitsAbove = popup.height() + modernime::WINDOW_MARGIN <= cursor.y() - workArea.top();
            if (fitsAbove && popup.bottom() >= cursor.y()) {
                app.exit(6);
                return;
            }
            if (!candidateHeaderFits(root)) {
                qWarning("Candidate header overlapped or clipped a number hint at large font sizes");
                app.exit(12);
                return;
            }
            smokeTestCandidateScroll(app, controller, *viewport, snapshot);
        });
    });
}
}

int main(int argc, char **argv) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Display Modern IME candidates and dictation feedback on X11."));
    parser.addOption({QStringLiteral("self-test"), QStringLiteral("Show a sample candidate window for visual verification")});
    parser.addOption({QStringLiteral("smoke-test"), QStringLiteral("Load and render one frame, then exit")});
    parser.addOption({QStringLiteral("smoke-test-voice-error"), QStringLiteral("Render a silent microphone error, then exit")});
    if (!modernime::prepareGui(argc, argv, parser, QStringLiteral("modern-ime-candidate-ui"))) return 1;

    // The candidate popup is a background component managed by systemd and
    // the engine's on-demand recovery. Desktop session restoration would
    // launch a second copy at login and race it for the D-Bus service name.
    QGuiApplication::setAttribute(Qt::AA_DisableSessionManager);
    QGuiApplication app(argc, argv);
    parser.process(app);

    modernime::CandidateController controller;
    auto bus = QDBusConnection::sessionBus();
    if (!modernime::quitOnBusDisconnect(bus, app)) return 1;
    if (!bus.registerObject(QStringLiteral("/org/modernime/UI1"), &controller, QDBusConnection::ExportAllSlots) ||
        !bus.registerService(QStringLiteral("org.modernime.UI1"))) {
        return 1;
    }

    const bool x11 = QGuiApplication::platformName() == QStringLiteral("xcb");
    // Avoid stale frames when the unmanaged X11 popup moves between keystrokes.
    // Respect an explicit Qt Quick backend and leave other processes unchanged.
    if (x11 && qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND") &&
        qEnvironmentVariableIsEmpty("QMLSCENE_DEVICE") && qEnvironmentVariableIsEmpty("QSG_RHI_BACKEND")) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    }
    QQuickView view;
    QObject::connect(&controller, &modernime::CandidateController::languageChanged, view.engine(), &QQmlEngine::retranslate);
    view.setColor(Qt::transparent);
    auto windowFlags = Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool |
                       Qt::WindowDoesNotAcceptFocus;
    // On X11, keep the candidate popup above desktop-shell popups such as the
    // Plasma launcher. WindowStaysOnTopHint alone still leaves it managed by
    // the window manager and therefore below some shell-owned popup layers.
    if (x11) {
        windowFlags |= Qt::X11BypassWindowManagerHint;
    }
    view.setFlags(windowFlags);
    view.setResizeMode(QQuickView::SizeViewToRootObject);
    view.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
    view.rootContext()->setContextProperty(QStringLiteral("emojiFontFamily"), emojiFontFamily(app));
    view.setSource(QUrl(QStringLiteral(MODERN_IME_QML_URL)));
    auto *root = view.rootObject();
    if (view.status() == QQuickView::Error || !root) return 2;

    const auto placeWindow = [&view, &controller, root] {
        const QSize size = root->size().toSize();
        if (controller.visible() && !size.isEmpty()) {
            view.setGeometry(QRect(controller.placeWindow(size), size));
        }
    };
    if (x11) {
        // Recheck the unmanaged surface after pending X11 configure events.
        // A late resize can leave the current candidates clipped until the next key.
        const auto checkSize = [&view, root, placeWindow] {
            if (view.isVisible() && view.size() != root->size().toSize()) placeWindow();
        };
        QObject::connect(&view, &QWindow::widthChanged, &view, checkSize, Qt::QueuedConnection);
        QObject::connect(&view, &QWindow::heightChanged, &view, checkSize, Qt::QueuedConnection);
    }
    QObject::connect(root, &QQuickItem::widthChanged, &view, placeWindow);
    QObject::connect(root, &QQuickItem::heightChanged, &view, placeWindow);
    QObject::connect(&controller, &modernime::CandidateController::changed, &view, [&] {
        if (controller.visible()) {
            placeWindow();
            if (!view.isVisible()) view.show();
            // A shell popup can be created after the candidate window. Raise
            // again on every snapshot without activating or stealing focus.
            view.raise();
        } else if (view.isVisible()) {
            view.hide();
        }
    });

    const bool visualSelfTest = parser.isSet(QStringLiteral("self-test"));
    const bool smokeTest = parser.isSet(QStringLiteral("smoke-test"));
    const bool voiceErrorSmokeTest = parser.isSet(QStringLiteral("smoke-test-voice-error"));
    modernime::PanelText expected;
    if (voiceErrorSmokeTest) expected.setEnglish(modernime::prefersEnglishInterface());
    bool voiceStartingVisible = false;
    if (visualSelfTest || smokeTest || voiceErrorSmokeTest) {
        modernime::CandidateSnapshot snapshot;
        snapshot.producer_id = "smoke-producer-before-restart";
        snapshot.sequence = 100;
        snapshot.preedit = "nihao";
        snapshot.candidates = {{"你好", "拼音", false, false}, {"nihao", "原文", false, true}};
        snapshot.cursor_x = 300;
        snapshot.cursor_y = 300;
        snapshot.cursor_height = 20;
        snapshot.visible = true;
        controller.ShowSnapshot(QString::fromUtf8(modernime::serialize(snapshot)));
        if (smokeTest) {
            snapshot.producer_id = "smoke-producer-after-restart";
            snapshot.sequence = 1;
            snapshot.preedit = "restart-ok";
            controller.ShowSnapshot(QString::fromUtf8(modernime::serialize(snapshot)));
        }
        if (voiceErrorSmokeTest) {
            modernime::VoiceEvent voice;
            voice.session_id = "silent-device-smoke";
            voice.state = modernime::VoiceState::Starting;
            controller.ShowVoiceEvent(QString::fromUtf8(modernime::serialize(voice)));
            voiceStartingVisible = controller.visible() &&
                controller.mode() == QString::fromStdString(expected.voiceStatus(voice.state));
            voice.state = modernime::VoiceState::Listening;
            voice.level = 0.25F;
            controller.ShowVoiceEvent(QString::fromStdString(modernime::serialize(voice)));
            voiceStartingVisible = voiceStartingVisible && controller.listening() && controller.voiceLevel() > 0;
            controller.ApplyConfig(2, QStringLiteral(R"({"protocol_version":1,"commit_raw_hotkey":"Control+Return","cancel_hotkey":"Alt+Escape"})"));
            voice.state = modernime::VoiceState::Review;
            voice.text = "你好";
            controller.ShowVoiceEvent(QString::fromStdString(modernime::serialize(voice)));
            const auto review = controller.candidates().value(0).toMap();
            modernime::ConfigSnapshot controls;
            controls.commit_raw_hotkey = "Control+Return";
            controls.cancel_hotkey = "Alt+Escape";
            voiceStartingVisible = voiceStartingVisible &&
                review.value(QStringLiteral("annotation")).toString() ==
                    QString::fromStdString(expected.voiceControlHint(voice.state, controls));
            voice.text = std::string(48, 'a') + "句尾";
            controller.ShowVoiceEvent(QString::fromStdString(modernime::serialize(voice)));
            const auto reviewText = [&] { return controller.candidates().value(0).toMap().value(QStringLiteral("text")).toString(); };
            const auto opening = QString(48, QLatin1Char('a'));
            voiceStartingVisible = voiceStartingVisible && reviewText() == opening;
            controller.ShowVoicePage(QStringLiteral("another-session"), 2);
            voiceStartingVisible = voiceStartingVisible && reviewText() == opening;
            controller.ShowVoicePage(QString::fromStdString(voice.session_id), 2);
            voiceStartingVisible = voiceStartingVisible && reviewText() == QStringLiteral("句尾");
            voice.text.clear();
            voice.state = modernime::VoiceState::Error;
            voice.error = modernime::ErrorCode::AudioStreamSilent;
            controller.ShowVoiceEvent(QString::fromUtf8(modernime::serialize(voice)));
        }
    }
    if (smokeTest) {
        QTimer::singleShot(50, &app, [&] {
            auto *screen = QGuiApplication::primaryScreen();
            const auto scale = screen ? screen->devicePixelRatio() : 1.0;
            const int expectedX = qRound(300 / std::max<qreal>(1.0, scale));
            const auto flags = view.flags();
            const bool x11LayeringOk = QGuiApplication::platformName() != QStringLiteral("xcb") ||
                                       flags.testFlag(Qt::X11BypassWindowManagerHint);
            const bool baselineOk = view.isVisible() && view.width() > 0 && view.height() > 0 &&
                                    controller.windowX() == expectedX && controller.preedit() == QStringLiteral("restart-ok") &&
                                    flags.testFlag(Qt::WindowStaysOnTopHint) && flags.testFlag(Qt::WindowDoesNotAcceptFocus) &&
                                    x11LayeringOk;
            const bool exposed = controller.Status().contains(QStringLiteral("restart-ok"));
            if (!screen || !baselineOk || !checkSyntheticCandidateGeometry() || exposed) {
                app.exit(3);
                return;
            }
            smokeTestCandidateGeometry(app, controller, view, *root, *screen);
        });
    } else if (voiceErrorSmokeTest) {
        QTimer::singleShot(50, &app, [&] {
            const auto items = controller.candidates();
            const auto item = items.isEmpty() ? QVariantMap{} : items.front().toMap();
            constexpr auto error = modernime::ErrorCode::AudioStreamSilent;
            if (!voiceStartingVisible || !view.isVisible() ||
                controller.mode() != QString::fromStdString(expected.voiceStatus(modernime::VoiceState::Error)) ||
                item.value(QStringLiteral("text")).toString() != QString::fromStdString(expected.voiceErrorText(error)) ||
                item.value(QStringLiteral("annotation")).toString() != QString::fromStdString(expected.voiceErrorHint(error))) {
                app.exit(4);
                return;
            }

            controller.ApplyConfig(3, QStringLiteral(R"({"protocol_version":1,"font_size":32,"theme":"moon-rabbit"})"));
            modernime::VoiceEvent review;
            review.session_id = "large-review";
            review.state = modernime::VoiceState::Review;
            for (int i = 0; i < 5; ++i) review.text += "开完会以后把文件发给我，";
            controller.ShowVoiceEvent(QString::fromStdString(modernime::serialize(review)));
            QTimer::singleShot(50, &app, [&] {
                const auto *viewport = root->findChild<QQuickItem *>(QStringLiteral("candidateEntries"));
                if (!viewport || viewport->height() <= 0 ||
                    viewport->property("contentHeight").toReal() > viewport->height() + 1) {
                    qWarning("Large dictation text or review shortcuts need scrolling");
                    app.exit(12);
                    return;
                }
                app.exit(0);
            });
        });
    }
    return app.exec();
}
