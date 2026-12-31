// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

// Based on Lightscreen areadialog.cpp, Copyright 2017  Christian Kaiser
// <info@ckaiser.com.ar> released under the GNU GPL2
// <https://www.gnu.org/licenses/gpl-2.0.txt>

// Based on KDE's KSnapshot regiongrabber.cpp, revision 796531, Copyright 2007
// Luca Gugelmann <lucag@student.ethz.ch> released under the GNU LGPL
// <http://www.gnu.org/licenses/old-licenses/library.txt>

#include "capturewidget.h"
#include "config/cacheutils.h"
#include "config/generalconf.h"
#include "core/flameshot.h"
#include "core/qguiappcurrentscreen.h"
#include "tools/abstracttwopointtool.h"
#include "tools/copy/copytool.h"
#include "tools/text/texttool.h"
#include "tools/text/textwidget.h"
#include "utils/abstractlogger.h"
#include "utils/dprscaling.h"
#include "utils/dragrouting.h"
#include "utils/selectionclamp.h"
#include "utils/undopending.h"
#include "utils/screengrabber.h"
#include "utils/screenshotsaver.h"
#include "widgets/capture/colorpicker.h"
#include "widgets/capture/hovereventfilter.h"
#include "widgets/capture/modificationcommand.h"
#include "widgets/capture/notifierbox.h"
#include "widgets/capture/overlaymessage.h"
#include "widgets/panel/sidepanelwidget.h"
#include "widgets/panel/utilitypanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QPaintEvent>
#include <QPainter>
#include <QScreen>
#include <QClipboard>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QWindow>

#if !defined(DISABLE_UPDATE_CHECKER)
#include "widgets/updatenotificationwidget.h"
#endif

#define MOUSE_DISTANCE_TO_START_MOVING 3

auto const MOUSE_WHEEL_TRESHOLD = 60;

namespace {
// Blur frames and number bubbles stay editable (select, move, drag
// handles, colour/size panel) while their own tool is still active,
// in the same compact style; pressing elsewhere places the next one.
bool editableWithActiveTool(CaptureTool::Type activeType,
                            CaptureTool::Type objectType)
{
    return (activeType == CaptureTool::TYPE_PIXELATE &&
            objectType == CaptureTool::TYPE_PIXELATE) ||
           (activeType == CaptureTool::TYPE_CIRCLECOUNT &&
            objectType == CaptureTool::TYPE_CIRCLECOUNT);
}
}

// CaptureWidget is the main component used to capture the screen. It contains
// an area of selection with its respective buttons.

// enableSaveWindow

CaptureWidget::CaptureWidget(const CaptureRequest& req,
                             bool fullScreen,
                             QWidget* parent)
  : QWidget(parent)
  , m_toolSizeByKeyboard(0)
  , m_mouseIsClicked(false)
  , m_captureDone(false)
  , m_previewEnabled(true)
  , m_adjustmentButtonPressed(false)
  , m_configError(false)
  , m_configErrorResolved(false)
#if !defined(DISABLE_UPDATE_CHECKER)
  , m_updateNotificationWidget(nullptr)
#endif
  , m_lastMouseWheel(0)
  , m_activeButton(nullptr)
  , m_activeTool(nullptr)
  , m_activeToolIsMoved(false)
  , m_toolWidget(nullptr)
  , m_panel(nullptr)
  , m_sidePanel(nullptr)
  , m_colorPicker(nullptr)
  , m_selection(nullptr)
  , m_magnifier(nullptr)
  , m_xywhDisplay(false)
  , m_existingObjectIsChanged(false)
  , m_startMove(false)
  , m_clipboardWorkaroundDone(false)

{
    m_undoStack.setUndoLimit(ConfigHandler().undoLimit());
    m_context.circleCount = 1;

    // Base config of the widget
    m_eventFilter = new HoverEventFilter(this);
    connect(m_eventFilter,
            &HoverEventFilter::hoverIn,
            this,
            &CaptureWidget::childEnter);
    connect(m_eventFilter,
            &HoverEventFilter::hoverOut,
            this,
            &CaptureWidget::childLeave);
    connect(&m_xywhTimer, &QTimer::timeout, this, &CaptureWidget::xywhTick);
    // else xywhTick keeps triggering when not needed
    m_xywhTimer.setSingleShot(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);
    m_opacity = m_config.contrastOpacity();
    m_uiColor = m_config.uiColor();
    m_contrastUiColor = m_config.contrastUiColor();
    setMouseTracking(true);
    initContext(fullScreen, req);

    ScreenGrabber grabber;
    QScreen* selectedScreen = nullptr;

#if (defined(Q_OS_WIN) || defined(Q_OS_MACOS))
    // Top left of the whole set of screens
    QPoint topLeft(0, 0);
#endif
    if (fullScreen) {
        bool ok = true;
        int preSelectedMonitor;
        if (req.hasSelectedMonitor()) {
            preSelectedMonitor = req.selectedMonitor();
        } else {
            preSelectedMonitor = -1;
        }
        m_context.screenshot =
          grabber.grabEntireDesktop(ok, preSelectedMonitor);
        if (!ok) {
            // Error already logged in ScreenGrabber
            this->close();
        }
        m_context.origScreenshot = m_context.screenshot;

        selectedScreen = grabber.getSelectedScreen();

#if defined(Q_OS_WIN)
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                       Qt::SubWindow // Hides the taskbar icon
        );
#endif
        // Position the window at the selected screen's position
        // (or the topLeft of all screens if no specific screen was selected)
        if (selectedScreen) {
            move(selectedScreen->geometry().topLeft());
        } else {
            for (QScreen* const screen : QGuiApplication::screens()) {
                QPoint topLeftScreen = screen->geometry().topLeft();

                if (topLeftScreen.x() < topLeft.x()) {
                    topLeft.setX(topLeftScreen.x());
                }
                if (topLeftScreen.y() < topLeft.y()) {
                    topLeft.setY(topLeftScreen.y());
                }
            }
            move(topLeft);
        }
        // On Windows, account for DPR when sizing the window
        QSize windowSize = pixmap().size();
        if (pixmap().devicePixelRatio() > 1.0) {
            windowSize = QSize(pixmap().width() / pixmap().devicePixelRatio(),
                               pixmap().height() / pixmap().devicePixelRatio());
        }
        resize(windowSize);

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
#elif defined(Q_OS_MACOS)
        if (!ConfigHandler().useNativeFullscreen()) {
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
        QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
        move(currentScreen->geometry().x(), currentScreen->geometry().y());
        resize(currentScreen->size());
// LINUX
#else
// Call cmake with -DFLAMESHOT_DEBUG_CAPTURE=ON to enable easier debugging
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        if (DesktopInfo().waylandDetected()) {
            setWindowFlags(Qt::BypassWindowManagerHint |
                           Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        } else {
            // Note: Qt::BypassWindowManagerHint is removed to fix x11 gnome
            // crash. It's needed on Cosmic
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
#endif

        // Always display on the selected screen (not spanning entire desktop)
        if (selectedScreen == nullptr) {
            selectedScreen = QGuiApplication::primaryScreen();
        }
        QRect screenGeom = selectedScreen->geometry();
        move(screenGeom.topLeft());
        resize(screenGeom.size());

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
        m_selectedScreen = selectedScreen;
#endif
    }

    QVector<QRect> areas;
    if (m_context.fullscreen) {
        // Always display on a single screen, normalized to (0, 0)
        QScreen* screenForAreas = selectedScreen;
        if (!screenForAreas) {
            screenForAreas = QGuiAppCurrentScreen().currentScreen();
        }
        if (!screenForAreas) {
            screenForAreas = QGuiApplication::primaryScreen();
        }
        QRect r = screenForAreas ? screenForAreas->geometry() : QRect();
        r.moveTo(0, 0);
        areas.append(r);
    } else {
        areas.append(rect());
    }

    m_buttonHandler = new ButtonHandler(this);
    m_buttonHandler->updateScreenRegions(areas);
    m_buttonHandler->hide();

    initButtons();
    initSelection(); // button handler must be initialized before
    initShortcuts(); // must be called after initSelection
    // compact magnifier while dragging the selection; hidden until then.
    m_magnifier = new MagnifierWidget(
      m_context.origScreenshot, m_uiColor, true, this);

    // Init color picker
    m_colorPicker = new ColorPicker(this);
    // Init notification widget
    m_notifierBox = new NotifierBox(this);
    initPanel();
    initStyleBar();
    initShapePanel();
    initPenPanel();

    // TODO: Make it more clear why this has moved. In Qt6 some timing related
    // to constructors / connect signals has changed so if initPanel is called
    // after the connect a SEGFAULT occurs
    connect(m_colorPicker,
            &ColorPicker::colorSelected,
            this,
            [this](const QColor& c) {
                m_context.mousePos = mapFromGlobal(QCursor::pos());
                setDrawColor(c);
            });
    m_colorPicker->hide();

    // Init tool size sigslots
    connect(this,
            &CaptureWidget::toolSizeChanged,
            this,
            &CaptureWidget::onToolSizeChanged);

    m_notifierBox->hide();
    connect(m_notifierBox, &NotifierBox::hidden, this, [this]() {
        // Show cursor if it was hidden while adjusting tool size.
        // Do NOT re-apply m_context.toolSize here: while editing a
        // selected object that snapped its size back to the tool
        // size ~600ms after every wheel/keyboard change. Sizes are
        // persisted immediately in onToolSizeChanged.
        updateCursor();
        m_toolSizeByKeyboard = 0;
    });

    m_config.checkAndHandleError();
    if (m_config.hasError()) {
        m_configError = true;
    }
    connect(
      ConfigHandler::getInstance(), &ConfigHandler::error, this, [=, this]() {
          m_configError = true;
          m_configErrorResolved = false;
          if (auto* overlay = OverlayMessage::instance()) {
              overlay->update();
          }
      });
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::errorResolved,
            this,
            [=, this]() {
                m_configError = false;
                m_configErrorResolved = true;
                if (auto* overlay = OverlayMessage::instance()) {
                    overlay->update();
                }
            });

    // OverlayMessage is a child widget, so use widget-local coordinates
    // In fullscreen mode, use the normalized area; otherwise use widget rect
    QRect overlayArea =
      m_context.fullscreen && !areas.isEmpty() ? areas.first() : rect();
    OverlayMessage::init(this, overlayArea);
    m_overlay = OverlayMessage::instance();

    if (m_config.showHelp()) {
        initHelpMessage();
        OverlayMessage::push(m_helpMessage);
    }

    initQuitPrompt();

    updateCursor();
}

CaptureWidget::~CaptureWidget()
{
#if defined(Q_OS_MACOS)
    for (QWidget* widget : qApp->topLevelWidgets()) {
        QString className(widget->metaObject()->className());
        if (0 ==
            className.compare(CaptureWidget::staticMetaObject.className())) {
            widget->showNormal();
            widget->hide();
            break;
        }
    }
#endif
    if (m_captureDone) {
        auto lastRegion = m_selection->geometry();
        const qreal scale = m_context.screenshot.devicePixelRatio();
        lastRegion.setTop(lastRegion.top() * scale);
        lastRegion.setBottom(lastRegion.bottom() * scale);
        lastRegion.setLeft(lastRegion.left() * scale);
        lastRegion.setRight(lastRegion.right() * scale);
        setLastRegion(lastRegion);
        QRect geometry(m_context.selection);
        geometry.setTopLeft(geometry.topLeft() + m_context.widgetOffset);
        if ((m_context.request.tasks() & CaptureRequest::SAVE) &&
            (m_context.request.tasks() & CaptureRequest::COPY)) {
            // Save runs before copy in the export: a cancelled save
            // dialog must cancel the copy too, and a successful save
            // must not be written again by "save after copy".
            expectCopyAfterSave();
        }
        Flameshot::instance()->exportCapture(
          pixmap(), geometry, m_context.request);
    } else if (!m_discardSilently) {
        emit Flameshot::instance() -> captureFailed();
    }
}

int CaptureWidget::monitorIndex() const
{
    return m_context.request.hasSelectedMonitor()
             ? m_context.request.selectedMonitor()
             : -1;
}

void CaptureWidget::discardSilently()
{
    m_discardSilently = true;
}

void CaptureWidget::setSharedShortcutsActive(bool active)
{
    for (auto* shortcut :
         findChildren<QShortcut*>(Qt::FindDirectChildrenOnly)) {
        shortcut->setContext(Qt::ApplicationShortcut);
        shortcut->setEnabled(active);
    }
}

void CaptureWidget::restoreWindowShortcuts()
{
    for (auto* shortcut :
         findChildren<QShortcut*>(Qt::FindDirectChildrenOnly)) {
        shortcut->setContext(Qt::WindowShortcut);
        shortcut->setEnabled(true);
    }
}

void CaptureWidget::setArmed(bool armed)
{
    if (m_armed == armed) {
        return;
    }
    m_armed = armed;

    // An unarmed display shows its screenshot untouched -- no shading and no
    // chrome -- so only the display under the pointer looks like capture mode.
    if (armed) {
        m_opacity = m_armedOpacity;
    } else {
        m_armedOpacity = m_opacity;
        m_opacity = 0;
    }

    if (m_magnifier && !armed) {
        m_magnifier->hide();
    }
    if (m_panelToggleButton) {
        m_panelToggleButton->setVisible(armed);
    }
    if (m_selection) {
        // Signals blocked: visibilityChanged would push the help message onto
        // the shared overlay, which may belong to another display.
        const QSignalBlocker blocker(m_selection);
        if (!armed && m_selection->isVisibleTo(this)) {
            m_selection->hide();
            m_selectionHiddenWhileUnarmed = true;
        } else if (armed && m_selectionHiddenWhileUnarmed) {
            m_selection->show();
            m_selectionHiddenWhileUnarmed = false;
        }
    }

    if (!armed) {
        if (m_panel) {
            m_panel->hide();
        }
        if (m_buttonHandler) {
            m_buttonHandler->hide();
        }
        // Every floating panel goes too: an unarmed display shows
        // its screenshot untouched, no chrome at all. Preserve a
        // colour panel forced open by its button so re-arming
        // brings it back as it was.
        const bool forcedColor = m_styleBarForcedColor;
        hidePanelsExcept(nullptr, true);
        m_styleBarForcedColor = forcedColor;
        updateColorButton();
        if (m_colorPicker) {
            m_colorPicker->hide();
        }
    } else if (m_buttonHandler && m_selection &&
               m_selection->isVisibleTo(this)) {
        // Not via geometrySettled: that would also run ACCEPT_ON_SELECT
        // before the user has selected anything.
        m_buttonHandler->updatePosition(m_selection->geometry());
        m_buttonHandler->show();
        updateStyleBar();
    }

    if (armed) {
        OverlayMessage::setActive(m_overlay);
        OverlayMessage::setVisibility(m_config.showHelp());
    } else if (m_overlay) {
        // Hidden directly rather than through the static accessor, which acts
        // on whichever display is active -- possibly not this one.
        m_overlay->setVisible(false);
    }

    update();
}

void CaptureWidget::enterEvent(QEnterEvent* event)
{
    emit pointerEnteredMonitor(monitorIndex());
    QWidget::enterEvent(event);
}

void CaptureWidget::initButtons()
{
    auto allButtonTypes = CaptureToolButton::getIterableButtonTypes();
    // Screenshot+ compact black-bar layout: the visible set is fixed -- Chữ, Bút,
    // Khung, Che mờ, Hoàn tác on the vertical bar and Hủy, Lưu,
    // Copy+Lưu, tick xanh on the action bar. A legacy "buttons" config
    // listing every Flameshot tool cannot bring the clutter back; the
    // hidden tools still exist below so their shortcuts keep working.
    auto visibleButtonTypes = CaptureToolButton::visibleButtonTypes();
    if (!((m_context.request.tasks() == CaptureRequest::NO_TASK) ||
          (m_context.request.tasks() == CaptureRequest::PRINT_GEOMETRY))) {
        // Preset export task: Save/Copy+Save would fight the preset, the
        // green tick finishes it. Drop them from the action bar only.
        visibleButtonTypes.removeOne(CaptureTool::TYPE_SAVE);
        visibleButtonTypes.removeOne(CaptureTool::TYPE_COPYSAVE);
    }
    QVector<CaptureToolButton*> vectorButtons;

    // Add all buttons but hide those that were disabled in the Interface config
    // This will allow keyboard shortcuts for those buttons to work
    for (CaptureTool::Type t : allButtonTypes) {
        auto* b = new CaptureToolButton(t, this);
        b->setColor(m_uiColor);
        b->hide();
        // must be enabled for SelectionWidget's eventFilter to work correctly
        b->setAttribute(Qt::WA_NoMousePropagation);
        makeChild(b);

        switch (t) {
            case CaptureTool::TYPE_UNDO:
            case CaptureTool::TYPE_REDO:
                // nothing to do, just skip non-dynamic buttons with existing
                // hard coded slots
                break;
            default:
                // Set shortcuts for a tool
                QString shortcut =
                  ConfigHandler().shortcut(QVariant::fromValue(t).toString());
                if (!shortcut.isNull()) {
                    auto shortcuts = newShortcut(shortcut, this, nullptr);
                    for (auto* sc : shortcuts) {
                        connect(sc, &QShortcut::activated, this, [=, this]() {
                            // Enter / Ctrl+C / Ctrl+S / Copy+Save with no
                            // selection must do nothing, never export the
                            // full screen. (Guarded again in setState.)
                            if (!hasSelection() &&
                                (t == CaptureTool::TYPE_ACCEPT ||
                                 t == CaptureTool::TYPE_COPY ||
                                 t == CaptureTool::TYPE_SAVE ||
                                 t == CaptureTool::TYPE_COPYSAVE)) {
                                return;
                            }
                            setState(b);
                        });
                    }
                }
                break;
        }

        m_tools[t] = b->tool();
        if (t == CaptureTool::TYPE_RECTANGLE ||
            t == CaptureTool::TYPE_ARROW || t == CaptureTool::TYPE_CIRCLE ||
            t == CaptureTool::TYPE_DRAWER ||
            t == CaptureTool::TYPE_CIRCLECOUNT) {
            m_shapeToolButtons[t] = b;
            if (t == CaptureTool::TYPE_RECTANGLE) {
                m_shapeBarButton = b;
            }
        }
        if (t == CaptureTool::TYPE_PENCIL ||
            t == CaptureTool::TYPE_MARKER) {
            m_penToolButtons[t] = b;
            if (t == CaptureTool::TYPE_PENCIL) {
                m_penBarButton = b;
            }
        }

        connect(b->tool(),
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        if (visibleButtonTypes.contains(t)) {
            connect(b,
                    &CaptureToolButton::pressedButtonLeftClick,
                    this,
                    &CaptureWidget::handleButtonLeftClick);

            if (b->tool()->isSelectable()) {
                connect(b,
                        &CaptureToolButton::pressedButtonRightClick,
                        this,
                        &CaptureWidget::handleButtonRightClick);
            }

            vectorButtons << b;
        }
    }
    m_buttonHandler->setButtons(vectorButtons);
    initColorButton();
}

void CaptureWidget::initColorButton()
{
    // colour button: a dot of the current draw colour in the
    // vertical bar, between Che mờ and Hoàn tác. Clicking opens the
    // detail panel on its colour section (4 colours + size slider).
    m_colorButton = new CaptureButton(this);
    m_colorButton->setColor(m_uiColor);
    m_colorButton->resize(56, 56);
    m_colorButton->setToolTip(QStringLiteral("Chọn màu"));
    m_colorButton->setAttribute(Qt::WA_NoMousePropagation);
    m_colorButton->hide();
    makeChild(m_colorButton);
    connect(m_colorButton, &QPushButton::clicked, this, [this]() {
        m_styleBarForcedColor = !m_styleBarForcedColor;
        if (m_styleBarForcedColor) {
            hidePanelsExcept(m_styleBar, true);
        }
        updateColorButton();
        updateStyleBar();
    });
    connect(this, &CaptureWidget::colorChanged, this, [this]() {
        updateColorButton();
    });
    updateColorButton();
    m_buttonHandler->setColorButton(m_colorButton);
}

void CaptureWidget::updateColorButton()
{
    if (!m_colorButton) {
        return;
    }
    const QColor current =
      m_context.color.isValid() ? m_context.color : m_config.drawColor();
    // colour button: white circle with the current colour as the
    // dot in the middle.
    QPixmap dot(64, 64);
    dot.fill(Qt::transparent);
    QPainter painter(&dot);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(0, 0, 0, 60), 2));
    painter.setBrush(Qt::white);
    painter.drawEllipse(QRectF(4, 4, 56, 56));
    painter.setPen(Qt::NoPen);
    painter.setBrush(current);
    painter.drawEllipse(QRectF(20, 20, 24, 24));
    painter.end();
    m_colorButton->setIcon(QIcon(dot));
    m_colorButton->setIconSize(QSize(34, 34));
    m_colorButton->setActive(m_styleBarForcedColor);
}

void CaptureWidget::handleButtonRightClick(CaptureToolButton* b)
{
    if (!b) {
        return;
    }
    if (b == m_shapeBarButton || b == m_penBarButton) {
        if (m_panel) {
            m_panel->hide();
        }
        handleButtonLeftClick(b);
        return;
    }

    // if button already selected, do not deselect it on right click
    if (!m_activeButton || m_activeButton != b) {
        setState(b);
    }
    showUtilityPanel();
}

void CaptureWidget::handleButtonLeftClick(CaptureToolButton* b)
{
    if (!b) {
        return;
    }
    if (b == m_shapeBarButton) {
        // The Hình button activates the current shape and opens
        // the white shape panel. Clicking it again while the panel
        // is open turns the tool off, back to plain selection
        // (resize/move the area without pressing Esc).
        const bool shapeActive =
          activeButtonToolType() == m_currentShape;
        if (shapeActive && m_shapePanel && m_shapePanel->isVisible()) {
            m_shapePanel->hide();
            uncheckActiveTool();
            m_shapeBarButton->setActive(false);
            updateSelectionState();
            return;
        }
        if (!shapeActive) {
            chooseShape(m_currentShape);
        }
        toggleShapePanel();
        return;
    }
    if (b == m_penBarButton) {
        // Same pattern for Bút vẽ / Highlight.
        const bool penActive = activeButtonToolType() == m_currentPen;
        if (penActive && m_penPanel && m_penPanel->isVisible()) {
            m_penPanel->hide();
            uncheckActiveTool();
            m_penBarButton->setActive(false);
            updateSelectionState();
            return;
        }
        if (!penActive) {
            choosePen(m_currentPen);
        }
        togglePenPanel();
        return;
    }
    if (m_shapePanel) {
        m_shapePanel->hide();
    }
    if (m_penPanel) {
        m_penPanel->hide();
    }
    setState(b);
    if (m_shapeBarButton && b != m_shapeBarButton) {
        m_shapeBarButton->setActive(false);
    }
    if (m_penBarButton && b != m_penBarButton) {
        m_penBarButton->setActive(false);
    }
}

void CaptureWidget::xywhTick()
{
    m_xywhDisplay = false;
    update();
}

void CaptureWidget::onDisplayGridChanged(bool display)
{
    m_displayGrid = display;
    repaint();
}

void CaptureWidget::onGridSizeChanged(int size)
{
    m_gridSize = size;
    repaint();
}

void CaptureWidget::startColorGrab()
{
    if (m_sidePanel) {
        m_sidePanel->startColorGrab();
    }
}

void CaptureWidget::showxywh()
{
    m_xywhDisplay = true;
    update();
    int timeout = m_config.showSelectionGeometryHideTime();
    if (timeout != 0) {
        m_xywhTimer.start(timeout);
    }
}

void CaptureWidget::initHelpMessage()
{
    QList<std::pair<QString, QString>> keyMap;
    keyMap << std::pair(tr("Mouse"), tr("Select screenshot area"));
    using CT = CaptureTool;
    // Minimal help: only the action-bar endings, no duplicate Copy.
    for (auto toolType :
         { CT::TYPE_ACCEPT, CT::TYPE_SAVE, CT::TYPE_COPYSAVE }) {
        if (!m_tools.contains(toolType)) {
            continue;
        }
        auto* tool = m_tools[toolType];
        QString shortcut =
          ConfigHandler().shortcut(QVariant::fromValue(toolType).toString());
        shortcut.replace("Return", "Enter");
        if (!shortcut.isEmpty()) {
            keyMap << std::pair(shortcut, tool->description());
        }
    }
    keyMap << std::pair(tr("Esc"), tr("Exit"));

    m_helpMessage = OverlayMessage::compileFromKeyMap(keyMap);
}

QPixmap CaptureWidget::pixmap()
{
    return m_context.selectedScreenshotArea();
}

// Finish whatever the current tool is doing, if there is a current active
// tool.
bool CaptureWidget::commitCurrentTool()
{
    if (m_activeTool) {
        flushSelectionChange();
        if (m_activeTool->type() == CaptureTool::TYPE_TEXT) {
            // Anchor = where the (clamped) editor actually sits, so
            // the committed text does not jump.
            clampToolWidgetIntoSelection();
            // Measure the real text size first, clamp inside the
            // selection, only then draw -- drawing first and
            // clamping after left the screenshot showing the text
            // at the unclamped (possibly outside) position.
            QPixmap sizing = m_context.origScreenshot;
            processPixmapWithTool(&sizing, m_activeTool);
            clampObjectIntoSelection(m_activeTool);
            drawToolsData();
        } else {
            processPixmapWithTool(&m_context.screenshot, m_activeTool);
            clampObjectIntoSelection(m_activeTool);
        }
        if (m_activeTool->isValid() && !m_activeTool->editMode() &&
            m_toolWidget) {
            pushToolToStack();
        }
        if (m_toolWidget) {
            m_toolWidget->update();
        }
        releaseActiveTool();
        return true;
    }
    return false;
}

void CaptureWidget::initQuitPrompt()
{
    m_quitPrompt = new QMessageBox;
    makeChild(m_quitPrompt);

    QString styleSheet =
      QStringLiteral(
        "QDialog { background-color: #FFFFFF; }"
        "QLabel, QCheckBox { color: #333333; }"
        "QPushButton { background-color: #FFFFFF; color: #333333;"
        " border: 1px solid #E1E4EA; border-radius: 6px; padding: 4px 14px; }"
        "QPushButton:hover { background-color: #E5F0FF; }"
        "QPushButton:default { background-color: %1; color: #FFFFFF;"
        " border-color: %1; }")
        .arg(m_uiColor.name());

    m_quitPrompt->setStyleSheet(styleSheet);
    m_quitPrompt->setWindowTitle(tr("Quit Capture"));
    m_quitPrompt->setText(tr("Are you sure you want to quit capture?"));
    m_quitPrompt->setIcon(QMessageBox::Icon::Question);
    m_quitPrompt->setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    m_quitPrompt->setDefaultButton(QMessageBox::No);

    auto* check = new QCheckBox(tr("Do not show this again"));
    m_quitPrompt->setCheckBox(check);

    // Call show() first, otherwise the correct geometry cannot be fetched
    // for centering the window on the screen
    m_quitPrompt->show();
    QRect position = m_quitPrompt->frameGeometry();
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    position.moveCenter(currentScreen->availableGeometry().center());
    m_quitPrompt->move(position.topLeft());
    m_quitPrompt->hide();

    QObject::connect(check, &QCheckBox::clicked, this, [](bool checked) {
        ConfigHandler().setShowQuitPrompt(!checked);
    });
}

bool CaptureWidget::promptQuit()
{
    return m_quitPrompt->exec() == QMessageBox::Yes;
}

bool CaptureWidget::hasSelection() const
{
    return m_selection && m_selection->isVisibleTo(this) &&
           !m_selection->geometry().isEmpty() &&
           !m_context.selection.isEmpty();
}

bool CaptureWidget::isEditingText() const
{
    return m_activeTool && m_activeTool->type() == CaptureTool::TYPE_TEXT &&
           m_toolWidget && m_toolWidget->isVisible();
}

void CaptureWidget::deleteToolWidgetOrClose()
{
    // Esc cancels the capture in one press, whatever tool/panel/picker is
    // open. The one exception is text editing: the first Esc finishes the
    // text (keeping it) and stays in the capture; the next Esc cancels.
    if (isEditingText()) {
        commitCurrentTool();
        setFocus();
        return;
    }
    if (m_config.showQuitPrompt()) {
        if (m_quitPrompt->isHidden() && promptQuit()) {
            close();
        }
    } else {
        close();
    }
}

void CaptureWidget::releaseActiveTool()
{
    if (m_activeTool) {
        if (m_activeTool->editMode()) {
            // Object shouldn't be deleted here because it is in the undo/redo
            // stack, just set current pointer to null
            m_activeTool->setEditMode(false);
            if (m_activeTool->isChanged()) {
                flushSelectionChange();
                pushObjectsStateToUndoStack();
            }
        } else {
            delete m_activeTool;
        }
        m_activeTool = nullptr;
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
}

void CaptureWidget::uncheckActiveTool()
{
    m_toolSizeByKeyboard = 0;
    // uncheck active tool
    m_panel->setToolWidget(nullptr);
    if (m_activeButton) {
        m_activeButton->setActive(false);
    }
    updateTool(activeButtonTool());
    m_activeButton = nullptr;
    releaseActiveTool();
    updateSelectionState();
    updateStyleBar();
    updateCursor();
}

void CaptureWidget::closeEvent(QCloseEvent* event)
{
#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    /* GNOME copy problem workaround, copy
       operation seems to work only when there
       is a visible window to retrieve the
       data from. On GNOME, the GUI should
       handle the copy operation, not the
       daemon.
    */
    const bool copyRequested =
      (m_context.request.tasks() & CaptureRequest::COPY);

    if (m_captureDone && copyRequested) {
        DesktopInfo desktopInfo;
        const bool needGnomeWorkaround =
          desktopInfo.waylandDetected() &&
          desktopInfo.windowManager() == DesktopInfo::GNOME;

        if (needGnomeWorkaround && !m_clipboardWorkaroundDone) {
            // Save BEFORE the workaround copy, in this process:
            // copying first meant a cancelled Copy+Save save dialog
            // still left the image on the clipboard, and the
            // save-after-copy setting was bypassed entirely. One
            // pixmap instance throughout so the handshake outcome
            // binds to the capture being copied.
            const QPixmap capture = pixmap();
            Flameshot::instance()->beginExport();
            const bool saveRequested =
              (m_context.request.tasks() & CaptureRequest::SAVE);
            if (saveRequested) {
                expectCopyAfterSave();
                bool hardFailure = false;
                if (m_context.request.path().isEmpty()) {
                    saveToFilesystemGUI(capture, &hardFailure);
                } else {
                    saveToFilesystem(capture,
                                     m_context.request.path(),
                                     QString(),
                                     &hardFailure);
                }
                if (hardFailure) {
                    Flameshot::instance()->noteExportFailure();
                }
                m_context.request.removeTask(CaptureRequest::SAVE);
            } else if (m_config.saveAfterCopy() &&
                       !m_config.savePath().isEmpty()) {
                bool hardFailure = false;
                saveToFilesystem(capture,
                                 m_config.savePath(),
                                 QObject::tr("Capture saved to clipboard."),
                                 &hardFailure);
                if (hardFailure) {
                    Flameshot::instance()->noteExportFailure();
                }
            }
            bool allowAutoSave = true;
            if (!takeCopySaveOutcome(capture, allowAutoSave)) {
                // Save dialog cancelled: cancel the whole Copy+Save,
                // copy nothing. Fall through to a normal close; the
                // destructor export then has no SAVE/COPY left.
                m_context.request.removeTask(CaptureRequest::COPY);
                AbstractLogger() << QObject::tr("Copy+Save cancelled.");
            } else {
                event->ignore();
                m_clipboardWorkaroundDone = true;
                m_context.request.removeTask(CaptureRequest::COPY);
                AbstractLogger::info()
                  << "GNOME Wayland detected; keeping capture window alive "
                     "until clipboard data is fetched.";
                if (!saveToClipboardGnomeWorkaround(capture, this)) {
                    Flameshot::instance()->noteExportFailure();
                    // Fall through to a normal close; the destructor
                    // export (remaining tasks only) must not reset
                    // the failure, so the CLI exits non-zero.
                } else {
                    return;
                }
            }
        }
    }
#endif

    QWidget::closeEvent(event);
}

void CaptureWidget::paintEvent(QPaintEvent* paintEvent)
{
    Q_UNUSED(paintEvent)
    QPainter painter(this);
    if (!painter.isActive()) {
        return;
    }
    GeneralConf::xywh_position position =
      static_cast<GeneralConf::xywh_position>(m_config.showSelectionGeometry());
    /* QPainter::save and restore is somewhat costly so we try to guess
       if we need to do it here. What that means is that if you add
       anything to the paintEvent and want to save/restore you should
       add a test to the below if statement -- also if you change
       any of the conditions that current trigger it you'll need to change here,
       too
    */
    bool save = false;
    if (m_xywhDisplay ||                           // clause 1: xywh display
        m_displayGrid ||                           // clause 2: display grid
        (m_activeTool && m_mouseIsClicked) ||      // clause 3: tool/click
        (m_previewEnabled && activeButtonTool() && // clause 4: mouse preview
         m_activeButton->tool()->showMousePreview())) {
        painter.save();
        save = true;
    }
    painter.drawPixmap(0, 0, m_context.screenshot);
    if (m_selection && m_xywhDisplay) {
        const QRect& selection = m_selection->geometry().normalized();
        const qreal scale = m_context.screenshot.devicePixelRatio();
        QRect xybox;
        QFontMetrics fm = painter.fontMetrics();

        QString xy =
          QString("%1x%2+%3+%4")
            .arg(QString::number(static_cast<int>(selection.width() * scale)),
                 QString::number(static_cast<int>(selection.height() * scale)),
                 QString::number(static_cast<int>(selection.left() * scale)),
                 QString::number(static_cast<int>(selection.top() * scale)));

        xybox = fm.boundingRect(xy);
        // the small numbers here are just margins so the text doesn't
        // smack right up to the box; they aren't critical and the box
        // size itself is tied to the font metrics
        xybox.adjust(0, 0, 10, 12);
        // in anticipation of making the position adjustable
        int x0, y0;
        // Move these to header

        switch (position) {
            case GeneralConf::xywh_top_left:
                x0 = selection.left();
                y0 = selection.top();
                break;
            case GeneralConf::xywh_bottom_left:
                x0 = selection.left();
                y0 = selection.bottom() - xybox.height();
                break;
            case GeneralConf::xywh_top_right:
                x0 = selection.right() - xybox.width();
                y0 = selection.top();
                break;
            case GeneralConf::xywh_bottom_right:
                x0 = selection.right() - xybox.width();
                y0 = selection.bottom() - xybox.height();
                break;
            case GeneralConf::xywh_center:
            default:
                x0 = selection.left() + (selection.width() - xybox.width()) / 2;
                y0 =
                  selection.top() + (selection.height() - xybox.height()) / 2;
        }

        QColor uicolor = ConfigHandler().uiColor();
        painter.setBrush(QColor(255, 255, 255, 230));
        painter.setPen(QPen(uicolor, 1));
        painter.drawRoundedRect(x0, y0, xybox.width(), xybox.height(), 4, 4);
        painter.setPen(QColor(0x33, 0x33, 0x33));
        painter.drawText(x0,
                         y0,
                         xybox.width(),
                         xybox.height(),
                         Qt::AlignVCenter | Qt::AlignHCenter,
                         xy);
    }

    if (m_displayGrid) {
        QColor uicolor = ConfigHandler().uiColor();
        uicolor.setAlpha(100);
        painter.setPen(uicolor);
        painter.setBrush(QBrush(uicolor));

        const auto scale{ m_context.screenshot.devicePixelRatio() };
        auto topLeft = mapToGlobal(m_context.selection.topLeft() / scale);
        topLeft.rx() -= topLeft.x() % m_gridSize;
        topLeft.ry() -= topLeft.y() % m_gridSize;
        topLeft = mapFromGlobal(topLeft);

        const auto step{ m_gridSize / scale };
        const auto radius{ 1 * scale };

        for (int y = topLeft.y(); y < m_context.selection.bottom() / scale;
             y += step) {
            for (int x = topLeft.x(); x < m_context.selection.right() / scale;
                 x += step) {
                painter.drawEllipse(x, y, radius, radius);
            }
        }
    }

    if (m_activeTool && m_mouseIsClicked) {
        // Same selection clip as processPixmapWithTool(): the live
        // preview (pixelate fringe included) stays inside the
        // selection, matching the committed export.
        painter.save();
        const QRect sel = selectionRect();
        if (!sel.isEmpty()) {
            painter.setClipRect(sel);
        }
        m_activeTool->process(painter, m_context.screenshot);
        painter.restore();
    } else if (m_previewEnabled && activeButtonTool() &&
               m_activeButton->tool()->showMousePreview()) {
        m_activeButton->tool()->paintMousePreview(painter, m_context);
    }
    if (save)
        painter.restore();
    // draw inactive region
    drawInactiveRegion(&painter);

    if (!isActiveWindow()) {
        drawErrorMessage(
          tr("Screenshot+ has lost focus. Keyboard shortcuts won't "
             "work until you click somewhere."),
          &painter);
    } else if (m_configError) {
        drawErrorMessage(ConfigHandler().errorMessage(), &painter);
    } else if (m_configErrorResolved) {
        drawErrorMessage(tr("Configuration error resolved. Launch `ScreenshotPlus "
                            "gui` again to apply it."),
                         &painter);
    }
}

void CaptureWidget::showColorPicker(const QPoint& pos)
{
    // Try to select new object if current pos out of active object
    auto toolItem = activeToolObject();
    if (!toolItem || (toolItem && !toolItem->boundingRect().contains(pos))) {
        selectToolItemAtPos(pos);
    }

    // save current state for undo/redo stack (never over a drag's
    // pre-drag backup)
    flushPendingObjectEdit();
    if (!m_dragBackupActive && m_panel->activeLayerIndex() >= 0) {
        m_captureToolObjectsBackup = m_captureToolObjects;
    }

    // Call color picker
    m_colorPicker->move(pos.x() - m_colorPicker->width() / 2,
                        pos.y() - m_colorPicker->height() / 2);
    m_colorPicker->raise();
    m_colorPicker->show();
}

bool CaptureWidget::startDrawObjectTool(const QPoint& pos)
{
    // Annotations only start inside the capture selection; the area
    // outside is not part of the exported image. Pressing there does
    // nothing (existing objects are still selectable via their own
    // hit test before this point).
    const QRect sel = selectionRect();
    if (sel.isEmpty() || !sel.contains(pos)) {
        return false;
    }
    if (activeButtonToolType() != CaptureTool::NONE &&
        activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        if (commitCurrentTool()) {
            return false;
        }
        m_activeTool = m_activeButton->tool()->copy(this);
        // One shared draw colour for every tool: the copy inherits
        // the button tool's stale colour, so force the current
        // shared colour onto it before drawing starts.
        if (m_context.color.isValid()) {
            m_activeTool->onColorChanged(m_context.color);
        }

        connect(this,
                &CaptureWidget::colorChanged,
                m_activeTool,
                &CaptureTool::onColorChanged);
        // No direct toolSizeChanged -> onSizeChanged connect: the
        // signal carries slider scale, Highlight objects store
        // slider+14. onToolSizeChanged converts for the tool being
        // drawn, so wheel/keys keep the +14.
        connect(m_activeTool,
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        m_context.mousePos = m_displayGrid ? snapToGrid(pos) : pos;
        m_activeTool->drawStart(m_context);

        return true;
    }
    return false;
}

void CaptureWidget::flushPendingObjectEdit()
{
    if (!m_existingObjectIsChanged) {
        return;
    }
    m_existingObjectIsChanged = false;
    if (UndoPending::shouldFlushPendingEdit(
          true, m_captureToolObjectsBackup.size())) {
        m_undoStack.push(new ModificationCommand(
          this, m_captureToolObjects, m_captureToolObjectsBackup));
    }
    m_captureToolObjectsBackup.clear();
}

void CaptureWidget::flushSelectionChange()
{
    if (!m_selectionChangePending) {
        return;
    }
    m_selectionChangePending = false;
    const bool selectionHidden = !m_selection->isVisibleTo(this);
    // One undo step for the whole selection change (objects
    // carried/clamped). The frame itself counts: expanding the
    // selection or shrinking it around the objects changes no
    // bounding box, but Ctrl+Z must still restore the old frame
    // instead of undoing the previous annotation.
    bool changed = m_selection->geometry().normalized() !=
                     m_selectionChangeStartGeometry ||
                   m_selectionObjectsBackup.size() !=
                     m_captureToolObjects.size();
    if (!changed) {
        for (int i = 0; i < m_captureToolObjects.size(); ++i) {
            auto before = m_selectionObjectsBackup.at(i);
            auto after = m_captureToolObjects.at(i);
            if (!before || !after ||
                before->boundingRect() != after->boundingRect()) {
                changed = true;
                break;
            }
        }
    }
    if (changed) {
        // Carry both geometries so undo/redo restore the frame
        // with the objects, never leaving restored annotations
        // outside a shrunken selection.
        // Cancelled/hidden selection: still record the step (the
        // objects were clamped), but suppress the show that
        // push()->redo() would otherwise trigger.
        m_suppressSelectionShowOnRestore = selectionHidden;
        m_undoStack.push(new ModificationCommand(
          this,
          m_captureToolObjects,
          m_selectionObjectsBackup,
          m_selection->geometry().normalized(),
          m_selectionChangeStartGeometry));
        m_suppressSelectionShowOnRestore = false;
    }
    m_selectionObjectsBackup.clear();
    m_selectionChangeStartGeometry = QRect();
}

void CaptureWidget::pushObjectsStateToUndoStack(bool allowEmptyBackup)
{
    // This push settles any pending colour/size edit too (its backup
    // is the one being pushed, or the caller's backup already
    // includes the edit): the flag must not survive to push a second,
    // phantom command with a cleared backup later.
    m_existingObjectIsChanged = false;
    if (UndoPending::shouldPushUndoState(m_captureToolObjects.size(),
                                         m_captureToolObjectsBackup.size(),
                                         allowEmptyBackup)) {
        m_undoStack.push(new ModificationCommand(
          this, m_captureToolObjects, m_captureToolObjectsBackup));
    }
    m_captureToolObjectsBackup.clear();
}

int CaptureWidget::displaySizeForObject(CaptureTool* tool) const
{
    if (!tool) {
        return m_context.toolSize;
    }
    // Highlight objects store slider+14 (see MarkerTool); the slider
    // and wheel edit the 1..30 slider scale.
    if (tool->type() == CaptureTool::TYPE_MARKER) {
        return qBound(1, tool->size() - 14, maxToolSize);
    }
    return tool->size();
}

int CaptureWidget::objectSizeFromDisplay(CaptureTool* tool,
                                         int displaySize) const
{
    if (tool && tool->type() == CaptureTool::TYPE_MARKER) {
        return qBound(1, displaySize, maxToolSize) + 14;
    }
    return displaySize;
}

void CaptureWidget::clampAllObjectsIntoSelection()
{
    if (selectionRect().isEmpty()) {
        return;
    }
    for (const auto& toolItem : m_captureToolObjects.captureToolObjects()) {
        clampObjectIntoSelection(toolItem);
    }
}

int CaptureWidget::selectToolItemAtPos(const QPoint& pos)
{
    // Try to select existing tool, "-1" - no active tool
    int activeLayerIndex = -1;
    auto selectionMouseSide = m_selection->getMouseSide(pos);
    if (m_activeButton.isNull() &&
        m_captureToolObjects.captureToolObjects().size() > 0 &&
        (selectionMouseSide == SelectionWidget::NO_SIDE ||
         selectionMouseSide == SelectionWidget::CENTER)) {
        auto toolItem = activeToolObject();
        if (!toolItem ||
            (toolItem && !toolItem->boundingRect().contains(pos))) {
            activeLayerIndex = m_captureToolObjects.find(pos, size());
            m_panel->setActiveLayer(activeLayerIndex);
            drawObjectSelection();
            // Panel sync happens in updateActiveLayer(); emitting
            // toolSizeChanged here would write the size back into
            // the object/bucket.
        }
    }
    return activeLayerIndex;
}

void CaptureWidget::mousePressEvent(QMouseEvent* e)
{
    // Before anything else: the press is what commits the user to this
    // display, and it is authoritative even if an Enter was dropped.
    emit editingStarted(monitorIndex());

    // A chord press (right/middle while left is held) must not
    // deselect, open the colour picker, or flush/split the drag
    // already in progress.
    if (e->button() != Qt::LeftButton &&
        (e->buttons() & Qt::LeftButton)) {
        return;
    }

    // Not on Wayland: see CaptureToolButton::mousePressEvent. A click here can
    // close the window too (accept on select, copy on double-click).
    if (QGuiApplication::platformName() != QLatin1String("wayland")) {
        activateWindow();
    }
    // A keyboard selection change may still be inside its settle
    // window: settle it as its own undo step before this press
    // mutates anything, or the stack order inverts.
    flushSelectionChange();
    m_startMove = false;
    m_mousePressedPos = e->pos();
    // The move threshold is measured from the press point, not
    // from the first move event (a single fast jump then never
    // crossed it, and slow drags needed threshold + first step).
    m_startMovePos = m_mousePressedPos;
    m_activeToolOffsetToMouseOnStart = QPoint();
    if (m_colorPicker->isVisible()) {
        updateCursor();
        return;
    }
    // Checked before the capture area can claim the press: a handle may sit
    // outside it.
    if (e->button() == Qt::LeftButton) {
        m_resizeHandle = resizeHandleAt(e->pos());
        if (m_resizeHandle != ResizeHandles::None) {
            m_mouseIsClicked = true;
            m_resizeTool = activeToolObject();
            m_resizeTool->beginHandleDrag(m_resizeHandle);
            flushPendingObjectEdit();
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_dragBackupActive = true;
            updateCursor();
            return;
        }
    }
    // reset object selection if capture area selection is active
    if (m_selection->getMouseSide(e->pos()) != SelectionWidget::CENTER) {
        m_panel->setActiveLayer(-1);
    }
    if (e->button() == Qt::RightButton) {
        if (m_activeTool && m_activeTool->editMode()) {
            return;
        }
        showColorPicker(m_mousePressedPos);
        return;
    } else if (e->button() == Qt::LeftButton) {
        m_mouseIsClicked = true;

        // compact blur frames and number bubbles: pressing on an
        // existing one selects it and drags it (handles resize it /
        // swing the number's pointer); pressing elsewhere starts a
        // new one. Multiple are allowed.
        if (activeButtonToolType() == CaptureTool::TYPE_PIXELATE ||
            activeButtonToolType() == CaptureTool::TYPE_CIRCLECOUNT) {
            const auto objects = m_captureToolObjects.captureToolObjects();
            for (int i = objects.size() - 1; i >= 0; --i) {
                if (objects.at(i) &&
                    objects.at(i)->type() == activeButtonToolType() &&
                    objects.at(i)->containsPoint(m_mousePressedPos)) {
                    m_panel->setActiveLayer(i);
                    // Grabbing the pointer tip or bubble edge of a
                    // number starts that handle drag at once, even
                    // if the number was not selected before.
                    const auto handle =
                      objects.at(i)->handleAt(m_mousePressedPos, 8);
                    if (handle != ResizeHandles::None) {
                        m_resizeHandle = handle;
                        m_resizeTool = objects.at(i);
                        m_resizeTool->beginHandleDrag(handle);
                        flushPendingObjectEdit();
                        m_captureToolObjectsBackup = m_captureToolObjects;
                        m_dragBackupActive = true;
                    }
                    drawToolsData();
                    updateCursor();
                    return;
                }
            }
            // Pressing empty space places the next frame / bubble:
            // drop the previous selection first, or the drag below
            // would move the previous object instead of drawing the
            // new one (only the first number could be placed).
            if (m_panel->activeLayerIndex() >= 0) {
                m_panel->setActiveLayer(-1);
                drawToolsData();
            }
        }

        // Pressing outside the selection while a drawing tool is
        // active starts a selection drag/resize (presses inside,
        // even near the edge, still draw),
        // not a new annotation: hand the mouse back to the
        // selection widget (it recorded the press side while
        // ignoring) instead of swallowing the drag. The tool stays
        // active; release re-applies ignore via
        // updateSelectionState().
        if (activeButtonToolType() != CaptureTool::NONE &&
            activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION &&
            !selectionRect().contains(m_mousePressedPos)) {
            // Commit an open text editor first, as a press outside
            // it always did.
            if (m_toolWidget &&
                !m_toolWidget->geometry().contains(m_mousePressedPos)) {
                commitCurrentTool();
                m_panel->setToolWidget(nullptr);
                drawToolsData();
                updateLayersPanel();
            }
            m_selection->setIgnoreMouse(false);
            return;
        }

        // Click using a tool excluding tool MOVE
        if (startDrawObjectTool(m_mousePressedPos)) {
            // return if success
            return;
        }
    }

    // Commit current tool if it has edit widget and mouse click is outside
    // of it
    if (m_toolWidget && !m_toolWidget->geometry().contains(e->pos())) {
        commitCurrentTool();
        m_panel->setToolWidget(nullptr);
        drawToolsData();
        updateLayersPanel();
    }

    selectToolItemAtPos(m_mousePressedPos);
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    int activeLayerIndex = m_panel->activeLayerIndex();
    if (activeLayerIndex != -1) {
        // Start object editing
        auto activeTool = m_captureToolObjects.at(activeLayerIndex);
        if (activeTool && activeTool->type() == CaptureTool::TYPE_TEXT) {
            updateLayersPanel();
            m_activeTool = m_captureToolObjects.at(activeLayerIndex);
            m_mouseIsClicked = false;
            m_context.mousePos = *m_activeTool->pos();
            flushPendingObjectEdit();
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_activeTool->setEditMode(true);
            drawToolsData();
            handleToolSignal(CaptureTool::REQ_ADD_CHILD_WIDGET);
            if (!m_activeTool.isNull()) {
                m_panel->setToolWidget(m_activeTool->configurationWidget());
            }
        }
    } else if (hasSelection() &&
               m_selection->geometry().contains(event->pos())) {
        // hasSelection(), not geometry alone: after cancel() the
        // hidden selection kept its old geometry, and a double-click
        // there copied the cancelled region.
        if ((event->button() == Qt::LeftButton) &&
            (m_config.copyOnDoubleClick())) {
            CopyTool copyTool;
            connect(&copyTool,
                    &CopyTool::requestAction,
                    this,
                    &CaptureWidget::handleToolSignal);
            copyTool.pressed(m_context);
            qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
        }
    }
}

void CaptureWidget::mouseMoveEvent(QMouseEvent* e)
{
    if (m_magnifier) {
        const CaptureTool::Type toolType = activeButtonToolType();
        const bool selectionTool = toolType == CaptureTool::NONE ||
                                   toolType == CaptureTool::TYPE_MOVESELECTION;
        const auto side = m_selection->getMouseSide(e->pos());
        const bool movingObject =
          m_panel->activeLayerIndex() >= 0 &&
          (side == SelectionWidget::CENTER ||
           side == SelectionWidget::NO_SIDE);
        const bool draggingSelection =
          m_config.showMagnifier() &&
          e->buttons() == Qt::LeftButton &&
          (selectionTool || !m_selection->ignoreMouse()) &&
          !m_activeTool &&
          m_resizeHandle == ResizeHandles::None && !movingObject &&
          !m_colorPicker->isVisible();
        if (draggingSelection) {
            m_magnifier->showAt(e->pos(), rect());
        } else {
            m_magnifier->hide();
        }
    }

    m_context.mousePos = e->pos();
    if (e->buttons() != Qt::LeftButton) {
        updateTool(activeButtonTool());
        updateCursor();
        return;
    }

    // The rest assumes that left mouse button is clicked. Drawing a
    // new object wins over moving the still-selected previous one
    // (see DragRouting): that is what lets numbers 2, 3, 4... be
    // placed right after number 1 without switching tools.
    const auto dragRoute = DragRouting::route(
      m_resizeHandle != ResizeHandles::None,
      m_activeTool != nullptr,
      m_activeTool && m_activeTool->editMode(),
      m_panel->activeLayerIndex() >= 0,
      activeToolObject() &&
        editableWithActiveTool(activeButtonToolType(),
                               activeToolObject()->type()),
      m_activeButton != nullptr);
    if (dragRoute == DragRouting::Route::ResizeHandle) {
        if (m_resizeTool && m_resizeTool == activeToolObject()) {
            update(paddedUpdateRect(m_resizeTool->boundingRect()));
            m_resizeTool->dragHandle(
              clampToSelection(m_displayGrid ? snapToGrid(e->pos())
                                             : e->pos()));
            clampObjectIntoSelection(m_resizeTool);
            m_activeToolIsMoved = true;
            drawToolsData();
        } else {
            m_resizeTool = nullptr;
            m_activeToolIsMoved = false;
        }
    } else if (dragRoute == DragRouting::Route::MoveObject) {
        // Move existing object (blur frames and number bubbles stay
        // movable while their own tool is active)
        if (!m_startMove) {
            // Check for the minimal offset to start moving an object,
            // measured from the press point (m_startMovePos).
            if ((e->pos() - m_startMovePos).manhattanLength() >
                MOUSE_DISTANCE_TO_START_MOVING) {
                m_startMove = true;
            }
        }
        if (m_startMove) {
            QPointer<CaptureTool> activeTool =
              m_captureToolObjects.at(m_panel->activeLayerIndex());
            if (!m_activeToolIsMoved) {
                setCursor(Qt::ClosedHandCursor);
                // Offset from the press point, not from wherever
                // the threshold happened to cross: the object then
                // follows the full drag instead of lagging behind
                // the cursor by the threshold distance. (Guarded by
                // m_activeToolIsMoved, not offset.isNull(): a press
                // exactly on the object origin has offset (0,0).)
                m_activeToolOffsetToMouseOnStart =
                  m_startMovePos - *activeTool->pos();
            }
            if (!m_activeToolIsMoved) {
                // save state before movement for undo stack
                flushPendingObjectEdit();
                m_captureToolObjectsBackup = m_captureToolObjects;
                m_dragBackupActive = true;
            }
            m_activeToolIsMoved = true;
            // update the old region of the selection, margins are added to
            // ensure selection outline is updated too
            update(paddedUpdateRect(activeTool->boundingRect()));
            activeTool->move(e->pos() - m_activeToolOffsetToMouseOnStart);
            clampObjectIntoSelection(activeTool);
            drawToolsData();
        }
    } else if (dragRoute == DragRouting::Route::DrawNew && m_activeTool) {
        // drawing with a tool; the stroke is clamped at the
        // selection border, never outside it
        const QPoint drawPos =
          clampToSelection(m_displayGrid ? snapToGrid(e->pos()) : e->pos());
        m_context.mousePos = drawPos;
        if (m_adjustmentButtonPressed) {
            m_activeTool->drawMoveWithAdjustment(drawPos);
            // The adjusted endpoint can land outside the selection
            // (45° compensation on the other axis) even though the
            // mouse point was clamped: pull it back to the border.
            if (auto* twoPoint =
                  dynamic_cast<AbstractTwoPointTool*>(m_activeTool.data())) {
                twoPoint->clampSecondPointTo(selectionRect());
            }
        } else {
            m_activeTool->drawMove(drawPos);
        }
        // update drawing object
        updateTool(m_activeTool);
        // Hides the buttons under the mouse. If the mouse leaves, it shows
        // them.
        if (m_buttonHandler->buttonsAreInside()) {
            const bool containsMouse =
              m_buttonHandler->contains(m_context.mousePos);
            if (containsMouse) {
                m_buttonHandler->hide();
            } else if (m_selection->isVisible()) {
                m_buttonHandler->show();
            }
        }
    }
    updateCursor();
}

void CaptureWidget::mouseReleaseEvent(QMouseEvent* e)
{
    // Only the left button ends a drag; releasing a chord button
    // mid-drag must not push/end it early.
    if (e->button() != Qt::LeftButton) {
        return;
    }
    if (m_magnifier) {
        m_magnifier->hide();
    }
    if (e->button() == Qt::LeftButton && m_colorPicker->isVisible()) {
        // Color picker
        if (m_colorPicker->isVisible() && m_panel->activeLayerIndex() >= 0 &&
            m_context.color.isValid()) {
            pushObjectsStateToUndoStack();
        }
        m_colorPicker->setNewColor();
        m_colorPicker->hide();
        if (!m_context.color.isValid()) {
            m_context.color = m_config.drawColor();
            showUtilityPanel();
        }
    } else if (m_mouseIsClicked && m_resizeHandle != ResizeHandles::None) {
        if (m_resizeTool && m_resizeTool == activeToolObject() &&
            m_activeToolIsMoved) {
            pushObjectsStateToUndoStack();
        } else {
            m_captureToolObjectsBackup.clear();
        }
        m_dragBackupActive = false;
    } else if (m_mouseIsClicked) {
        if (m_activeTool) {
            // end draw/edit, clamped at the selection border
            m_activeTool->drawEnd(clampToSelection(m_context.mousePos));
            if (m_activeTool->isValid() &&
                !m_activeTool->boundingRect().isEmpty() &&
                !SelectionClamp::intersects(m_activeTool->boundingRect(),
                                            selectionRect())) {
                // Nothing of the object lies inside the capture:
                // discard it without an undo step.
                if (!m_toolWidget) {
                    releaseActiveTool();
                }
            } else if (m_activeTool->isValid()) {
                pushToolToStack();
            } else if (!m_toolWidget) {
                releaseActiveTool();
            }
        } else {
            if (m_activeToolIsMoved) {
                m_activeToolIsMoved = false;
                pushObjectsStateToUndoStack();
            }
        }
        m_dragBackupActive = false;
    }
    m_mouseIsClicked = false;
    m_activeToolIsMoved = false;
    m_dragBackupActive = false;
    m_resizeHandle = ResizeHandles::None;
    m_resizeTool = nullptr;

    updateSelectionState();
    updateCursor();
}

/**
 * Was updateThickness.
 * - Update tool mouse preview
 * - Show notifier box displaying the new thickness
 * - Update selected object thickness
 */
int CaptureWidget::currentToolSize()
{
    auto selectedObject = activeToolObject();
    if (selectedObject && !m_activeTool && selectedObject->size() > 0) {
        return displaySizeForObject(selectedObject);
    }
    return m_context.toolSize;
}

void CaptureWidget::setToolSize(int size)
{
    auto selectedObject = activeToolObject();
    const bool editingObject = selectedObject && !m_activeTool;
    int oldSize = currentToolSize();
    // Wheel/keyboard follow the slider range: 1..30 for stroke, text
    // and rectangle; Che mờ keeps its 1..8 blur scale. The range
    // follows the object being edited when there is one, even with
    // no tool active.
    const CaptureTool::Type sizeType =
      editingObject ? selectedObject->type() : activeButtonToolType();
    const int maxSize = sizeType == CaptureTool::TYPE_PIXELATE
                          ? maxPixelateSize
                          : maxToolSize;
    if (!editingObject &&
        (activeButtonToolType() == CaptureTool::NONE ||
         activeButtonToolType() == CaptureTool::TYPE_MOVESELECTION)) {
        // No drawing tool, no object: nowhere for the size to
        // belong. Writing it would pollute the shared thickness
        // bucket (Move has no size of its own).
        return;
    }
    const int newSize = qBound(1, size, maxSize);
    if (!editingObject) {
        m_context.toolSize = newSize;
    }
    updateTool(activeButtonTool());

    QScreen* topLeftScreen = QGuiAppCurrentScreen().currentScreen();
    QPoint topLeft(0, 0);
    if (topLeftScreen) {
        topLeft = topLeftScreen->geometry().topLeft();
    } else {
        QScreen* primary = QGuiApplication::primaryScreen();
        if (primary) {
            topLeft = primary->geometry().topLeft();
        }
    }
    int offset = m_notifierBox->width() / 4;
    m_notifierBox->move(mapFromGlobal(topLeft) + QPoint(offset, offset));
    m_notifierBox->showMessage(QString::number(newSize));

    if (newSize != oldSize) {
        emit toolSizeChanged(newSize);
    }
}

void CaptureWidget::keyPressEvent(QKeyEvent* e)
{
    // If the key is a digit, change the tool size
    bool ok;
    int digit = e->text().toInt(&ok);
    if (ok && ((e->modifiers() == Qt::NoModifier) ||
               e->modifiers() == Qt::KeypadModifier)) { // digit received
        const bool editingObject = activeToolObject() && !m_activeTool;
        if (!editingObject &&
            (activeButtonToolType() == CaptureTool::NONE ||
             activeButtonToolType() ==
               CaptureTool::TYPE_MOVESELECTION)) {
            // No size to edit: the digit must not linger in the
            // accumulator and leak into the next tool's size.
            m_toolSizeByKeyboard = 0;
        } else {
        m_toolSizeByKeyboard = 10 * m_toolSizeByKeyboard + digit;
        setToolSize(m_toolSizeByKeyboard);
        if (currentToolSize() != m_toolSizeByKeyboard) {
            // Clipped by setToolSize (or no tool/object to size):
            // next digit starts a fresh number. Comparing against
            // currentToolSize (not m_context.toolSize) keeps
            // two-digit entry working while editing an object,
            // whose size does not live in the context.
            m_toolSizeByKeyboard = 0;
        }
        }
    } else {
        m_toolSizeByKeyboard = 0;
    }

    if (!m_selection->isVisible()) {
        return;
    } else if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = true;
        updateCursor();
    } else if (e->key() == Qt::Key_Enter) {
        // Make no difference for Return and Enter keys
        QCoreApplication::postEvent(
          this,
          new QKeyEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier));
    }
}

void CaptureWidget::keyReleaseEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = false;
        updateCursor();
    }
}

void CaptureWidget::wheelEvent(QWheelEvent* e)
{
    /* Mouse scroll usually gives value 120, not more or less, just how many
     * times.
     * Touchpad gives the value 2 or more (usually 2-8), it doesn't give
     * too big values like mouse wheel on normal scrolling, so it is almost
     * impossible to scroll. It's easier to calculate number of requests and do
     * not accept events faster that one in 200ms.
     * */
    int toolSizeOffset = 0;
    if (qAbs(e->angleDelta().y()) >= MOUSE_WHEEL_TRESHOLD) {
        auto const delta =
          qMax(qMin(e->angleDelta().y() / MOUSE_WHEEL_TRESHOLD, 1), -1);
        if (activeButtonTool() &&
            activeButtonTool()->handleMouseWheelEvent(
              delta, m_adjustmentButtonPressed, m_context)) {
            this->repaint();
            return;
        }
        toolSizeOffset = delta;
    } else {
        // touchpad scroll
        qint64 current = QDateTime::currentMSecsSinceEpoch();
        if ((current - m_lastMouseWheel) > 200) {
            if (e->angleDelta().y() > 0) {
                toolSizeOffset = 1;
            } else if (e->angleDelta().y() < 0) {
                toolSizeOffset = -1;
            }
            m_lastMouseWheel = current;
        } else {
            return;
        }
    }

    setToolSize(currentToolSize() + toolSizeOffset);
}

void CaptureWidget::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    if (!m_context.fullscreen) {
        m_panel->setFixedHeight(height());
        m_buttonHandler->updateScreenRegions(rect());
    }
}

void CaptureWidget::moveEvent(QMoveEvent* e)
{
    QWidget::moveEvent(e);
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // If a compositor moved the window to the wrong screen, move it back
    if (m_context.fullscreen && m_selectedScreen &&
        geometry().topLeft() != m_selectedScreen->geometry().topLeft()) {
        move(m_selectedScreen->geometry().topLeft());
    }
#endif
}

void CaptureWidget::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::ActivationChange) {
        QPoint bottomRight = rect().bottomRight();
        // Update the message in the bottom right corner. A rough estimate is
        // used for the update rect
        update(QRect(bottomRight - QPoint(1000, 200), bottomRight));
    }
}

void CaptureWidget::initContext(bool fullscreen, const CaptureRequest& req)
{
    m_context.color = m_config.drawColor();
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    m_context.mousePos = mapFromGlobal(QCursor::pos());
    m_context.toolSize = m_config.drawThickness();
    m_context.fullscreen = fullscreen;

    // initialize m_context.request
    m_context.request = req;
}

void CaptureWidget::initPanel()
{
    // Use widget-local coordinates (rect()) for all child widgets
    // Child widgets use parent-relative coordinate system, not global screen
    // coords
    QRect panelRect = rect();

    // Screenshot+ minimal layout: no "Tool Settings" edge toggle. The
    // utility panel is still reachable by right-clicking a tool button.
    m_panel = new UtilityPanel(this);
    m_panel->hide();
    makeChild(m_panel);
#if defined(Q_OS_MACOS)
    m_panel->setFixedWidth(static_cast<int>(m_colorPicker->width() * 1.5));
    m_panel->setFixedHeight(height());
#else
    // Panel uses widget-local coordinates (parent-relative)
    panelRect.setWidth(m_colorPicker->width() * 1.5);
    m_panel->setGeometry(panelRect);
#endif
    connect(m_panel,
            &UtilityPanel::layerChanged,
            this,
            &CaptureWidget::updateActiveLayer);
    connect(m_panel,
            &UtilityPanel::moveUpClicked,
            this,
            &CaptureWidget::onMoveCaptureToolUp);
    connect(m_panel,
            &UtilityPanel::moveDownClicked,
            this,
            &CaptureWidget::onMoveCaptureToolDown);

    // This widget covers exactly the area the screenshot was taken from, so its
    // own top-left is that area's origin on the desktop. Looked up by geometry
    // rather than through screen(), which runs before the window exists here
    // and can answer with the primary display instead of this one.
    const QPoint captureOrigin = geometry().topLeft();
    const QScreen* captureScreen = QGuiApplication::screenAt(captureOrigin);
    // The rendering density sets how far the magnifier zooms; it is not how the
    // capture is sampled, which follows the pixmap's own ratio.
    const qreal displayScale =
      captureScreen != nullptr ? captureScreen->devicePixelRatio() : qreal(1.0);

    m_sidePanel = new SidePanelWidget(
      &m_context.screenshot, captureOrigin, displayScale, this);
    connect(m_sidePanel,
            &SidePanelWidget::colorChanged,
            this,
            &CaptureWidget::setDrawColor);
    connect(m_sidePanel,
            &SidePanelWidget::toolSizeChanged,
            this,
            &CaptureWidget::onToolSizeChanged);
    connect(this,
            &CaptureWidget::colorChanged,
            m_sidePanel,
            &SidePanelWidget::onColorChanged);
    connect(this,
            &CaptureWidget::toolSizeChanged,
            m_sidePanel,
            &SidePanelWidget::onToolSizeChanged);
    connect(m_sidePanel,
            &SidePanelWidget::togglePanel,
            m_panel,
            &UtilityPanel::toggle);
    connect(m_sidePanel, &SidePanelWidget::showPanel, this, [this]() {
        showUtilityPanel();
    });
    connect(m_sidePanel, &SidePanelWidget::hidePanel, this, [this]() {
        m_panel->hide();
        updateStyleBar();
    });
    connect(m_sidePanel,
            &SidePanelWidget::displayGridChanged,
            this,
            &CaptureWidget::onDisplayGridChanged);
    connect(m_sidePanel,
            &SidePanelWidget::gridSizeChanged,
            this,
            &CaptureWidget::onGridSizeChanged);
    // TODO replace with a CaptureWidget signal
    emit m_sidePanel->colorChanged(m_context.color);
    emit toolSizeChanged(m_context.toolSize);
    m_panel->pushWidget(m_sidePanel);

    // Fill undo/redo/history list widget
    m_panel->fillCaptureTools(m_captureToolObjects.captureToolObjects());
}

#if !defined(DISABLE_UPDATE_CHECKER)
void CaptureWidget::showAppUpdateNotification(const QString& appLatestVersion,
                                              const QString& appLatestUrl)
{
    if (!ConfigHandler().checkForUpdates()) {
        // option check for updates disabled
        return;
    }
    if (nullptr == m_updateNotificationWidget) {
        m_updateNotificationWidget =
          new UpdateNotificationWidget(this, appLatestVersion, appLatestUrl);
    }
#if defined(Q_OS_MACOS)
    int ax = (width() - m_updateNotificationWidget->width()) / 2;
#else
    QRect helpRect;
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    if (currentScreen) {
        helpRect = currentScreen->geometry();
    } else {
        helpRect = QGuiApplication::primaryScreen()->geometry();
    }
    int ax = helpRect.left() +
             ((helpRect.width() - m_updateNotificationWidget->width()) / 2);
#endif
    m_updateNotificationWidget->move(ax, 0);
    makeChild(m_updateNotificationWidget);
    m_updateNotificationWidget->show();
}
#endif

void CaptureWidget::initSelection()
{
    // Be mindful of the order of statements, so that slots are called properly
    m_selection = new SelectionWidget(m_uiColor, this);
    QRect initialSelection = m_context.request.initialSelection();
    connect(m_selection, &SelectionWidget::geometryChanged, this, [this]() {
        QRect constrainedToCaptureArea =
          m_selection->geometry().intersected(rect());
        m_context.selection = extendedRect(constrainedToCaptureArea);

        // Annotations belong to the selection: moving it carries
        // them along, shrinking/growing clamps them back inside
        // (never deletes them). One undo step per drag, pushed on
        // geometrySettled.
        const QRect newGeometry = m_selection->geometry().normalized();
        // Dragging out a brand-new selection (press outside the old
        // one) must not carry/clamp existing annotations into the
        // intermediate 1x1 geometry; they stay where they were.
        // Only deliberate move/shrink of the existing selection
        // clamps. Restoring geometry from undo/redo likewise.
        if (!m_restoringSelectionGeometry &&
            !m_lastSelectionGeometry.isEmpty() &&
            newGeometry != m_lastSelectionGeometry) {
            if (!m_selectionChangePending) {
                flushPendingObjectEdit();
                m_selectionObjectsBackup = m_captureToolObjects;
                m_selectionChangeStartGeometry = m_lastSelectionGeometry;
                m_selectionChangePending = true;
            }
            // A brand-new selection replaces the frame (undoable
            // via the pending step above) but must not carry/clamp
            // existing annotations into its intermediate geometry.
            if (m_selection->isStartingNewSelection()) {
                m_lastSelectionGeometry = newGeometry;
                m_buttonHandler->hide();
                if (m_styleBar) {
                    m_styleBar->hide();
                    m_styleBarForcedColor = false;
                    updateColorButton();
                }
                if (m_shapePanel) {
                    m_shapePanel->hide();
                }
                if (m_penPanel) {
                    m_penPanel->hide();
                }
                updateCursor();
                updateSizeIndicator();
                OverlayMessage::pop();
                return;
            }
            const bool movedOnly =
              newGeometry.size() == m_lastSelectionGeometry.size();
            const QPoint delta =
              newGeometry.topLeft() - m_lastSelectionGeometry.topLeft();
            for (const auto& toolItem :
                 m_captureToolObjects.captureToolObjects()) {
                if (!toolItem || !toolItem->pos()) {
                    continue;
                }
                if (movedOnly && !delta.isNull()) {
                    toolItem->move(*toolItem->pos() + delta);
                }
                clampObjectIntoSelection(toolItem);
                if (auto* textTool =
                      dynamic_cast<TextTool*>(toolItem.data());
                    textTool && !newGeometry.isEmpty()) {
                    // Committed text re-wraps to the space the new
                    // selection leaves it (from its clamped anchor
                    // to the right border, at most the selection
                    // width): narrowing the selection below the
                    // text width used to leave the old wrap width
                    // in place, so the overflow was simply clipped
                    // out of the exported area. The committed width
                    // caps the result, so widening again restores
                    // the committed shape instead of un-wrapping it.
                    const int availableWidth = qMax(
                      1,
                      qMin(newGeometry.width(),
                           newGeometry.right() + 1 -
                             textTool->pos()->x()));
                    textTool->setWrapWidth(availableWidth, true);
                    // Re-wrapping grows the height: clamp again so
                    // the taller text is pulled back inside instead
                    // of spilling past the bottom border.
                    clampObjectIntoSelection(toolItem);
                }
            }
            if (auto* textWidget =
                  dynamic_cast<TextWidget*>(m_toolWidget)) {
                // The open editor follows a selection move and
                // re-wraps on resize, instead of keeping stale
                // bounds from when it was opened.
                if (movedOnly && !delta.isNull()) {
                    textWidget->move(textWidget->pos() + delta);
                }
                clampToolWidgetIntoSelection();
            }
            drawToolsData();
        }
        // A first selection (no prior frame) creates no undo step:
        // seeding m_lastSelectionGeometry with the intermediate
        // 1x1 geometry would make the rest of the drag look like a
        // frame change from that 1x1. geometrySettled records the
        // finished frame instead.
        if (!newGeometry.isEmpty() &&
            !(m_selection->isStartingNewSelection() &&
              m_lastSelectionGeometry.isEmpty())) {
            m_lastSelectionGeometry = newGeometry;
        }
        m_buttonHandler->hide();
        if (m_styleBar) {
            m_styleBar->hide();
            m_styleBarForcedColor = false;
            updateColorButton();
        }
        if (m_shapePanel) {
            m_shapePanel->hide();
        }
        if (m_penPanel) {
            m_penPanel->hide();
        }
        // No updateStyleBar() here: the colour panel stays hidden
        // while the selection is changing; geometrySettled shows
        // it again at the new position.
        updateCursor();
        updateSizeIndicator();
        OverlayMessage::pop();
    });
    connect(m_selection, &SelectionWidget::geometrySettled, this, [this]() {
        if (QApplication::mouseButtons() & Qt::LeftButton) {
            // The keyboard settle window expired mid-drag: settling
            // now would flush a partial drag as its own undo step
            // and flash the panels. Defer; the release settles too.
            m_selection->scheduleGeometrySettled();
            return;
        }
        flushSelectionChange();
        if (dynamic_cast<TextWidget*>(m_toolWidget)) {
            clampToolWidgetIntoSelection();
        }
        if (m_selection->isVisibleTo(this)) {
            if (!m_selection->geometry().isEmpty()) {
                m_lastSelectionGeometry =
                  m_selection->geometry().normalized();
            }
            auto& req = m_context.request;
            if (req.tasks() & CaptureRequest::ACCEPT_ON_SELECT) {
                req.removeTask(CaptureRequest::ACCEPT_ON_SELECT);
                m_captureDone = true;
                close();
            }
            m_buttonHandler->updatePosition(m_selection->geometry());
            m_buttonHandler->show();
            updateStyleBar();
        } else {
            // No selection: no floating panel may linger (cancel /
            // Ctrl+Backspace path included). Forget the cancelled
            // frame too: the next drag is a first selection again,
            // not a replacement whose undo would resurrect the
            // cancelled frame. Hidden only because this display is
            // unarmed is not a cancel: keep the frame for re-arming.
            if (!m_selectionHiddenWhileUnarmed) {
                m_lastSelectionGeometry = QRect();
            }
            m_buttonHandler->hide();
            hidePanelsExcept(nullptr, true);
            // The colour picker is not hidden here: this settle can
            // come from the left release that picks a colour on the
            // part of the picker outside the selection, and the
            // release handler still has to apply it. cancel() and
            // setArmed(false) hide the picker directly.
        }
    });
    connect(m_selection, &SelectionWidget::visibilityChanged, this, [this]() {
        if (!m_selection->isVisible() && !m_helpMessage.isEmpty()) {
            OverlayMessage::push(m_helpMessage);
        }
    });
    if (!initialSelection.isNull()) {
        const qreal scale = m_context.screenshot.devicePixelRatio();
        initialSelection.setTop(initialSelection.top() / scale);
        initialSelection.setBottom(initialSelection.bottom() / scale);
        initialSelection.setLeft(initialSelection.left() / scale);
        initialSelection.setRight(initialSelection.right() / scale);
        // A preset/last region from another monitor layout must not
        // start partly or wholly outside this capture.
        initialSelection = initialSelection.normalized().intersected(rect());
    }
    m_selection->setGeometry(initialSelection);
    m_selection->setVisible(!initialSelection.isEmpty());
    if (!initialSelection.isEmpty()) {
        m_context.selection = extendedRect(m_selection->geometry());
        emit m_selection->geometrySettled();
    }
}

void CaptureWidget::setState(CaptureToolButton* b)
{
    if (!b) {
        return;
    }
    // A half-typed two-digit size belongs to the previous tool.
    m_toolSizeByKeyboard = 0;
    if (!hasSelection()) {
        const CaptureTool::Type t = b->tool()->type();
        if (t == CaptureTool::TYPE_ACCEPT || t == CaptureTool::TYPE_COPY ||
            t == CaptureTool::TYPE_SAVE || t == CaptureTool::TYPE_COPYSAVE) {
            return;
        }
    }

    commitCurrentTool();
    if (m_toolWidget && m_activeTool) {
        if (m_activeTool->isValid()) {
            pushToolToStack();
        } else {
            releaseActiveTool();
        }
    }
    if (m_activeButton != b) {
        auto backup = m_activeTool;
        // The tool is active during the pressed().
        // This must be done in order to handle tool requests correctly.
        m_activeTool = b->tool();
        m_activeTool->pressed(m_context);
        m_activeTool = backup;
    }

    if (b->tool()->isSelectable()) {
        if (m_activeButton != b) {
            if (m_activeButton) {
                m_activeButton->setActive(false);
            }
            m_activeButton = b;
            m_activeButton->setActive(true);
            m_panel->setActiveLayer(-1);
            m_panel->setToolWidget(b->tool()->configurationWidget());
        } else if (m_activeButton) {
            m_panel->clearToolWidget();
            m_activeButton->setActive(false);
            m_activeButton = nullptr;
        }
        if (m_activeButton) {
            m_context.toolSize =
              m_config.toolSize(activeButtonToolType());
            emit toolSizeChanged(m_context.toolSize);
        }
        // Toggle-off keeps the selected object editable; loading
        // the NONE/shared bucket and emitting it would overwrite
        // that object's size (blur level 2 -> shared 8).
        // Switching tools must not lose the chosen colour: size is
        // remembered per tool, colour is one shared value that the
        // newly selected tool adopts immediately.
        if (m_context.color.isValid()) {
            b->tool()->onColorChanged(m_context.color);
        }
        updateCursor();
        updateSelectionState();
        updateTool(b->tool());
    }
    // Keyboard shortcuts can switch Bút vẽ / Highlight directly;
    // keep the bar button icon + highlight in sync with reality.
    const CaptureTool::Type activeType = activeButtonToolType();
    if (activeType == CaptureTool::TYPE_PENCIL ||
        activeType == CaptureTool::TYPE_MARKER) {
        m_currentPen = activeType;
        refreshPenPanel();
    }
    if (m_penBarButton) {
        m_penBarButton->setActive(
          activeType == CaptureTool::TYPE_PENCIL ||
          activeType == CaptureTool::TYPE_MARKER);
    }
    // Same for shapes switched by keyboard shortcut: the Hình bar
    // button adopts the shape's icon and highlight.
    const bool shapeType = activeType == CaptureTool::TYPE_RECTANGLE ||
                           activeType == CaptureTool::TYPE_ARROW ||
                           activeType == CaptureTool::TYPE_CIRCLE ||
                           activeType == CaptureTool::TYPE_DRAWER ||
                           activeType == CaptureTool::TYPE_CIRCLECOUNT;
    if (shapeType) {
        m_currentShape = activeType;
        refreshShapePanel();
    }
    if (m_shapeBarButton) {
        m_shapeBarButton->setActive(shapeType);
    }
    updateStyleBar();
}

void CaptureWidget::handleToolSignal(CaptureTool::Request r)
{
    switch (r) {
        case CaptureTool::REQ_CLOSE_GUI:
            close();
            break;
        case CaptureTool::REQ_HIDE_GUI:
            hide();
            break;
        case CaptureTool::REQ_UNDO_MODIFICATION:
            undo();
            break;
        case CaptureTool::REQ_REDO_MODIFICATION:
            redo();
            break;
        case CaptureTool::REQ_SHOW_COLOR_PICKER:
            // TODO
            break;
        case CaptureTool::REQ_CAPTURE_DONE_OK:
            m_captureDone = true;
            break;
        case CaptureTool::REQ_CLEAR_SELECTION:
            if (m_panel->activeLayerIndex() >= 0) {
                m_panel->setActiveLayer(-1);
                drawToolsData(false);
            }
            break;
        case CaptureTool::REQ_ADD_CHILD_WIDGET:
            if (!m_activeTool) {
                break;
            }
            if (m_toolWidget) {
                m_toolWidget->hide();
                delete m_toolWidget;
                m_toolWidget = nullptr;
            }
            m_toolWidget = m_activeTool->widget();
            if (m_toolWidget) {
                makeChild(m_toolWidget);
                m_context.mousePos = clampToSelection(m_context.mousePos);
                m_toolWidget->move(m_context.mousePos);
                // Bounds before show: showEvent/adjustSize then
                // keeps the editor inside the selection from the
                // first keystroke, anchor in sync.
                clampToolWidgetIntoSelection();
                m_toolWidget->show();
                clampToolWidgetIntoSelection();
                m_toolWidget->setFocus();
            }
            break;
        case CaptureTool::REQ_ADD_EXTERNAL_WIDGETS:
            if (!m_activeTool) {
                break;
            } else {
                QWidget* w = m_activeTool->widget();
                w->setAttribute(Qt::WA_DeleteOnClose);
                w->activateWindow();
                w->show();
                Flameshot::instance()->setExternalWidget(true);
            }
            break;
        case CaptureTool::REQ_INCREASE_TOOL_SIZE:
            setToolSize(currentToolSize() + 1);
            break;
        case CaptureTool::REQ_DECREASE_TOOL_SIZE:
            setToolSize(currentToolSize() - 1);
            break;
        case CaptureTool::REQ_COMMIT_CURRENT_TOOL: {
            const bool editingExistingTool =
              m_activeTool && m_activeTool->editMode();
            if (commitCurrentTool()) {
                if (editingExistingTool) {
                    m_panel->setToolWidget(nullptr);
                }
                drawToolsData();
                updateLayersPanel();
            }
            break;
        }
        default:
            break;
    }
}

/**
 * Was setDrawThickness
 * - Update config options
 * - Update tool object thickness
 */
void CaptureWidget::onToolSizeChanged(int t)
{
    // Editing a selected object: change only that object, with the
    // pre-edit state backed up FIRST so undo restores the original.
    // The tool's remembered default size (context + config) is not
    // overwritten by selecting/editing an existing object.
    auto selectedObject = activeToolObject();
    if (selectedObject && !m_activeTool) {
        flushSelectionChange();
        const int maxSize =
          selectedObject->type() == CaptureTool::TYPE_PIXELATE
            ? maxPixelateSize
            : maxToolSize;
        if (m_dragBackupActive) {
            // The drag owns the backup; this edit joins the same
            // undo step instead of snapshotting mid-drag.
            m_activeToolIsMoved = true;
        } else if (!m_existingObjectIsChanged) {
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_existingObjectIsChanged = true;
        }
        selectedObject->onSizeChanged(
          objectSizeFromDisplay(selectedObject, qBound(1, t, maxSize)));
        if (selectedObject->type() == CaptureTool::TYPE_TEXT) {
            // Text area only resizes in process(): measure the real
            // size before clamping, or the clamp uses the old box.
            QPixmap sizing = m_context.origScreenshot;
            processPixmapWithTool(&sizing, selectedObject);
        }
        clampObjectIntoSelection(selectedObject);
        drawToolsData();
        updateTool(selectedObject);
        updateStyleBar();
        repaint();
        return;
    }

    if (activeButtonToolType() == CaptureTool::NONE ||
        activeButtonToolType() == CaptureTool::TYPE_MOVESELECTION) {
        // No drawing tool: do not write into any size bucket.
        // Resync both sliders to the real current size so neither
        // keeps showing the rejected value.
        updateStyleBar();
        return;
    }
    m_context.toolSize = t;

    // Persist the new size straight away. This was previously deferred until
    // the NotifierBox finished hiding, which meant a size set from the side
    // panel was never saved at all, since that path never shows the notifier,
    // and a size set with the wheel or the keyboard was lost whenever the
    // capture was completed before the notifier's timeout had elapsed.
    m_config.setToolSize(activeButtonToolType(), t);

    CaptureTool* tool = activeButtonTool();
    if (tool && tool->showMousePreview()) {
        setCursor(Qt::BlankCursor);
        tool->onSizeChanged(t);
    }

    // update tool size of object being drawn (selected-object edits
    // returned early above). t is slider scale; convert to the
    // object's stored scale (Highlight stores slider+14).
    if (m_activeTool != nullptr) {
        m_activeTool->onSizeChanged(objectSizeFromDisplay(m_activeTool, t));
        if (m_activeTool->type() == CaptureTool::TYPE_TEXT) {
            QPixmap sizing = m_context.origScreenshot;
            processPixmapWithTool(&sizing, m_activeTool);
            clampObjectIntoSelection(m_activeTool);
            if (m_toolWidget && m_activeTool->pos()) {
                m_toolWidget->move(*m_activeTool->pos());
                clampToolWidgetIntoSelection();
            }
            drawToolsData();
        }
        updateTool(m_activeTool);
    }

    // Force a repaint to prevent artifacting
    this->repaint();
}

void CaptureWidget::setDrawColor(const QColor& c)
{
    m_context.color = c;
    if (m_context.color.isValid()) {
        // Persist through the same ConfigHandler instance that reads
        // it back (initContext / tool size). Writing through a
        // temporary instance let the member instance's cached
        // QSettings overwrite the new colour on its next sync, so
        // the next tool/capture fell back to the old colour.
        m_config.setDrawColor(m_context.color);
        emit colorChanged(c);
        // The shared colour applies to the current tool right away,
        // and every tool selected afterwards adopts it in setState.
        if (CaptureTool* tool = activeButtonTool()) {
            tool->onColorChanged(c);
        }
        // Update mouse preview
        updateTool(activeButtonTool());

        // Recolour the selected object (not while drawing a new
        // one), backing up the pre-edit state first for undo.
        auto toolItem = activeToolObject();
        if (toolItem && !m_activeTool) {
            flushSelectionChange();
            if (m_dragBackupActive) {
                m_activeToolIsMoved = true;
            } else if (!m_existingObjectIsChanged) {
                m_captureToolObjectsBackup = m_captureToolObjects;
                m_existingObjectIsChanged = true;
            }
            toolItem->onColorChanged(c);
            drawToolsData();
        }
    }
}

void CaptureWidget::updateActiveLayer(int layer)
{
    // TODO - refactor this part, make all objects to work with
    // m_activeTool->isChanged() and remove m_existingObjectIsChanged
    if (m_activeTool && m_activeTool->type() == CaptureTool::TYPE_TEXT &&
        m_activeTool->isChanged()) {
        commitCurrentTool();
    }

    if (m_toolWidget) {
        // Release active tool if it is in the editing mode but not changed and
        // has editing widget (ex: text tool)
        releaseActiveTool();
    }

    m_toolSizeByKeyboard = 0;
    flushSelectionChange();
    flushPendingObjectEdit();
    drawToolsData();
    drawObjectSelection();
    updateSelectionState();
    // Selecting an object must sync both size sliders to that
    // object, or the first slider nudge jumps its size.
    updateStyleBar();
}

void CaptureWidget::onMoveCaptureToolUp(int captureToolIndex)
{
    flushSelectionChange();
    flushPendingObjectEdit();
    m_captureToolObjectsBackup = m_captureToolObjects;
    auto tool = m_captureToolObjects.at(captureToolIndex);
    m_captureToolObjects.removeAt(captureToolIndex);
    m_captureToolObjects.insert(captureToolIndex - 1, tool);
    pushObjectsStateToUndoStack();
    updateLayersPanel();
}

void CaptureWidget::onMoveCaptureToolDown(int captureToolIndex)
{
    flushSelectionChange();
    flushPendingObjectEdit();
    m_captureToolObjectsBackup = m_captureToolObjects;
    auto tool = m_captureToolObjects.at(captureToolIndex);
    m_captureToolObjects.removeAt(captureToolIndex);
    m_captureToolObjects.insert(captureToolIndex + 1, tool);
    pushObjectsStateToUndoStack();
    updateLayersPanel();
}

void CaptureWidget::selectAll()
{
    m_selection->show();
    m_selection->setGeometry(rect());
    emit m_selection->geometrySettled();
    m_buttonHandler->show();
    updateSelectionState();
}

void CaptureWidget::removeToolObject(int index)
{
    --index;
    if (index >= 0 && index < m_captureToolObjects.size()) {
        // in case this tool is circle counter
        const CaptureTool::Type currentToolType =
          m_captureToolObjects.at(index)->type();
        flushSelectionChange();
        flushPendingObjectEdit();
        m_captureToolObjectsBackup = m_captureToolObjects;
        update(
          paddedUpdateRect(m_captureToolObjects.at(index)->boundingRect()));
        if (currentToolType == CaptureTool::TYPE_CIRCLECOUNT) {
            int removedCircleCount = m_captureToolObjects.at(index)->count();
            --m_context.circleCount;
            // Decrement circle counter numbers starting from deleted circle
            for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
                auto toolItem = m_captureToolObjects.at(cnt);
                if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
                    continue;
                }
                auto circleTool = m_captureToolObjects.at(cnt);
                if (circleTool->count() >= removedCircleCount) {
                    circleTool->setCount(circleTool->count() - 1);
                }
            }
        }
        m_captureToolObjects.removeAt(index);
        pushObjectsStateToUndoStack();
        drawToolsData();
        updateLayersPanel();
    }
}

void CaptureWidget::initShortcuts()
{
    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_UNDO")), this, SLOT(undo()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_REDO")), this, SLOT(redo()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_TOGGLE_PANEL")),
                this,
                SLOT(togglePanel()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_GRAB_COLOR")),
                this,
                SLOT(startColorGrab()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_LEFT")),
                m_selection,
                SLOT(resizeLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_RIGHT")),
                m_selection,
                SLOT(resizeRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_UP")),
                m_selection,
                SLOT(resizeUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_DOWN")),
                m_selection,
                SLOT(resizeDown()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_LEFT")),
                m_selection,
                SLOT(symResizeLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_RIGHT")),
                m_selection,
                SLOT(symResizeRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_UP")),
                m_selection,
                SLOT(symResizeUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_DOWN")),
                m_selection,
                SLOT(symResizeDown()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_LEFT")),
                m_selection,
                SLOT(moveLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_RIGHT")),
                m_selection,
                SLOT(moveRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_UP")),
                m_selection,
                SLOT(moveUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_DOWN")),
                m_selection,
                SLOT(moveDown()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_CANCEL")),
                this,
                SLOT(cancel()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_DELETE_CURRENT_TOOL")),
      this,
      SLOT(deleteCurrentTool()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_COMMIT_CURRENT_TOOL")),
      this,
      SLOT(commitCurrentTool()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SELECT_ALL")),
                this,
                SLOT(selectAll()));

    newShortcut(Qt::Key_Escape, this, SLOT(deleteToolWidgetOrClose()));
}

void CaptureWidget::deleteCurrentTool()
{
    flushSelectionChange();
    m_panel->slotButtonDelete(true);
    drawObjectSelection();
    updateStyleBar();
}

void CaptureWidget::updateSizeIndicator()
{
    if (m_config.showSelectionGeometry()) {
        showxywh();
    }
    if (m_sizeIndButton) {
        const QRect& selection = extendedSelection();
        m_sizeIndButton->setText(
          QStringLiteral("%1\n%2").arg(selection.width(), selection.height()));
    }
}

ResizeHandles::Handle CaptureWidget::resizeHandleAt(const QPoint& pos)
{
    auto toolItem = activeToolObject();
    const bool editable =
      toolItem &&
      editableWithActiveTool(activeButtonToolType(), toolItem->type());
    if ((m_activeButton && !editable) || !toolItem ||
        toolItem->editMode()) {
        return ResizeHandles::None;
    }
    const int tolerance = 8;
    return toolItem->handleAt(pos, tolerance);
}

void CaptureWidget::updateCursor()
{
    // m_context.mousePos rather than QCursor::pos(): Wayland gives a client
    // no global cursor position.
    std::optional<Qt::CursorShape> objectCursor;
    auto toolItem = activeToolObject();
    const bool objectSelected =
      toolItem && !toolItem->editMode() &&
      (!m_activeButton ||
       editableWithActiveTool(activeButtonToolType(), toolItem->type()));
    if (objectSelected) {
        auto handle =
          m_resizeTool ? m_resizeHandle : resizeHandleAt(m_context.mousePos);
        objectCursor = ResizeHandles::objectCursor(
          handle,
          m_activeToolIsMoved,
          toolItem->boundingRect().contains(m_context.mousePos));
    }
    if (m_colorPicker && m_colorPicker->isVisible()) {
        setCursor(Qt::ArrowCursor);
    } else if (objectCursor) {
        setCursor(*objectCursor);
    } else if (m_activeButton != nullptr &&
               activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        setCursor(Qt::CrossCursor);
    } else if (!objectSelected &&
               m_selection->getMouseSide(mapFromGlobal(QCursor::pos())) !=
                 SelectionWidget::NO_SIDE) {
        // While an object is selected the selection ignores the mouse and
        // unsets its cursor; cursor() would then return this widget's own,
        // freezing whatever was last shown.
        setCursor(m_selection->cursor());
    } else if (activeButtonToolType() == CaptureTool::TYPE_MOVESELECTION) {
        setCursor(Qt::OpenHandCursor);
    } else {
        setCursor(Qt::CrossCursor);
    }
}

void CaptureWidget::updateSelectionState()
{
    auto toolType = activeButtonToolType();
    if (toolType == CaptureTool::TYPE_MOVESELECTION) {
        m_selection->setIdleCentralCursor(Qt::OpenHandCursor);
        m_selection->setIgnoreMouse(false);
    } else {
        m_selection->setIdleCentralCursor(Qt::ArrowCursor);
        if (toolType == CaptureTool::NONE) {
            m_selection->setIgnoreMouse(m_panel->activeLayerIndex() != -1);
        } else {
            m_selection->setIgnoreMouse(true);
        }
    }
}

void CaptureWidget::updateTool(CaptureTool* tool)
{
    if (!tool || !tool->showMousePreview()) {
        return;
    }

    static QRect oldPreviewRect, oldToolObjectRect;

    QRect previewRect(tool->mousePreviewRect(m_context));
    previewRect += QMargins(previewRect.width(),
                            previewRect.height(),
                            previewRect.width(),
                            previewRect.height());

    QRect toolObjectRect = paddedUpdateRect(tool->boundingRect());

    // old rects are united with current rects to handle sudden mouse movement
    update(previewRect);
    update(toolObjectRect);
    update(oldPreviewRect);
    update(oldToolObjectRect);

    oldPreviewRect = previewRect;
    oldToolObjectRect = toolObjectRect;
}

void CaptureWidget::updateLayersPanel()
{
    m_panel->fillCaptureTools(m_captureToolObjects.captureToolObjects());
}

void CaptureWidget::pushToolToStack()
{
    flushSelectionChange();
    // append current tool to the new state
    if (m_activeTool && m_activeButton) {
        disconnect(this,
                   &CaptureWidget::colorChanged,
                   m_activeTool,
                   &CaptureTool::onColorChanged);
        if (m_panel->toolWidget()) {
            disconnect(m_panel->toolWidget(), nullptr, m_activeTool, nullptr);
        }

        // disable signal connect for updating layer because it may call this
        // function again on text objects
        m_panel->blockSignals(true);

        const bool selectNew =
          m_activeTool->type() == CaptureTool::TYPE_PIXELATE ||
          m_activeTool->type() == CaptureTool::TYPE_CIRCLECOUNT;
        // Final clamp inside the selection (e.g. text whose width
        // would overflow the right/bottom border). Text sizes its
        // area in process(), so run it once on a copy first.
        if (m_activeTool->type() == CaptureTool::TYPE_TEXT) {
            QPixmap sizing = m_context.origScreenshot;
            processPixmapWithTool(&sizing, m_activeTool);
        }
        clampObjectIntoSelection(m_activeTool);
        flushPendingObjectEdit();
        m_captureToolObjectsBackup = m_captureToolObjects;
        m_captureToolObjects.append(m_activeTool);
        pushObjectsStateToUndoStack(true);
        releaseActiveTool();
        drawToolsData();
        updateLayersPanel();
        if (selectNew) {
            // Show the new blur frame / number bubble selected with
            // its handles, ready to move/stretch in the same compact style; the
            // colour and size panel then edits this object.
            m_panel->setActiveLayer(m_captureToolObjects.size() - 1);
            drawToolsData();
        }

        // restore signal connection for updating layer
        m_panel->blockSignals(false);
    }
}

void CaptureWidget::drawToolsData(bool drawSelection)
{
    if (m_selection) {
        m_selection->setKeepVisibleOnOutsideClick(
          !m_captureToolObjects.captureToolObjects().isEmpty());
    }
    // TODO refactor this for performance. The objects should not all be updated
    // at once every time
    QPixmap pixmapItem = m_context.origScreenshot;
    for (const auto& toolItem : m_captureToolObjects.captureToolObjects()) {
        processPixmapWithTool(&pixmapItem, toolItem);
        update(paddedUpdateRect(toolItem->boundingRect()));
    }

    m_context.screenshot = pixmapItem;
    if (drawSelection) {
        drawObjectSelection();
    }
}

void CaptureWidget::drawObjectSelection()
{
    auto toolItem = activeToolObject();
    if (toolItem && !toolItem->editMode()) {
        QPainter painter(&m_context.screenshot);
        toolItem->drawObjectSelection(painter);
        // Selecting an object must not overwrite the tool's own
        // remembered size; the slider reads the object's size in
        // updateStyleBar() instead.
        // A selected blur frame / number bubble stays editable while
        // its own tool is active (compact); other tools keep the
        // old behaviour.
        if (activeToolObject() && m_activeButton &&
            !editableWithActiveTool(activeButtonToolType(),
                                    toolItem->type())) {
            uncheckActiveTool();
        }
    }
}

void CaptureWidget::processPixmapWithTool(QPixmap* pixmap, CaptureTool* tool)
{
    QPainter painter(pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    // Annotations live inside the capture selection only. The clip
    // also tells PixelateTool where the selection border is, so its
    // fringe sampling never reads pixels outside the selection.
    const QRect sel = selectionRect();
    if (!sel.isEmpty()) {
        painter.setClipRect(sel);
    }
    tool->process(painter, *pixmap);
}

CaptureTool* CaptureWidget::activeButtonTool() const
{
    if (m_activeButton == nullptr) {
        return nullptr;
    }
    return m_activeButton->tool();
}

CaptureTool::Type CaptureWidget::activeButtonToolType() const
{
    auto* activeTool = activeButtonTool();
    if (activeTool == nullptr) {
        return CaptureTool::NONE;
    }
    return activeTool->type();
}

QPoint CaptureWidget::snapToGrid(const QPoint& point) const
{
    QPoint snapPoint = mapToGlobal(point);

    const auto scale{ m_context.screenshot.devicePixelRatio() };

    snapPoint.setX((qRound(snapPoint.x() / double(m_gridSize)) * m_gridSize));
    snapPoint.setY((qRound(snapPoint.y() / double(m_gridSize)) * m_gridSize));

    return mapFromGlobal(snapPoint);
}

QPointer<CaptureTool> CaptureWidget::activeToolObject()
{
    return m_captureToolObjects.at(m_panel->activeLayerIndex());
}

void CaptureWidget::makeChild(QWidget* w)
{
    w->setParent(this);
    w->installEventFilter(m_eventFilter);
}

void CaptureWidget::restoreCircleCountState()
{
    int largest = 0;
    for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
        auto toolItem = m_captureToolObjects.at(cnt);
        if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
            continue;
        }
        if (toolItem->count() > largest) {
            largest = toolItem->count();
        }
    }
    m_context.circleCount = largest + 1;
}

/**
 * @brief Wrapper around `new QShortcut`, properly handling Enter/Return.
 */
QList<QShortcut*> CaptureWidget::newShortcut(const QKeySequence& key,
                                             QWidget* parent,
                                             const char* slot)
{
    QList<QShortcut*> shortcuts;
    QString strKey = key.toString();
    if (strKey.contains("Enter") || strKey.contains("Return")) {
        strKey.replace("Enter", "Return");
        shortcuts << new QShortcut(strKey, parent, slot);
        strKey.replace("Return", "Enter");
        shortcuts << new QShortcut(strKey, parent, slot);
    } else {
        shortcuts << new QShortcut(key, parent, slot);
    }
    return shortcuts;
}


QRect CaptureWidget::selectionRect() const
{
    if (!m_selection || !m_selection->isVisibleTo(this)) {
        return {};
    }
    return m_selection->geometry().normalized();
}

QPoint CaptureWidget::clampToSelection(const QPoint& pos) const
{
    return SelectionClamp::clampPoint(pos, selectionRect());
}

void CaptureWidget::clampObjectIntoSelection(CaptureTool* tool)
{
    if (!tool) {
        return;
    }
    const QRect sel = selectionRect();
    if (sel.isEmpty()) {
        return;
    }
    const QPoint delta =
      SelectionClamp::deltaToFit(tool->boundingRect(), sel);
    if (!delta.isNull() && tool->pos()) {
        tool->move(*tool->pos() + delta);
    }
}

void CaptureWidget::clampToolWidgetIntoSelection()
{
    if (!m_toolWidget) {
        return;
    }
    const QRect sel = selectionRect();
    if (sel.isEmpty()) {
        return;
    }
    if (auto* textWidget = dynamic_cast<TextWidget*>(m_toolWidget)) {
        // Bounds first: adjustSize() caps/shifts the editor inside
        // the selection as the text grows.
        textWidget->setBoundsRect(sel);
    }
    QPoint p = m_toolWidget->pos();
    p.setX(qBound(sel.left(),
                  p.x(),
                  qMax(sel.left(), sel.right() + 1 - m_toolWidget->width())));
    p.setY(qBound(sel.top(),
                  p.y(),
                  qMax(sel.top(),
                       sel.bottom() + 1 - m_toolWidget->height())));
    m_toolWidget->move(p);
    // The anchor follows the editor, so committing does not jump
    // the text back to the unclamped position.
    m_context.mousePos = p;
    if (m_activeTool && m_activeTool->type() == CaptureTool::TYPE_TEXT) {
        m_activeTool->move(p);
        if (auto* textTool = dynamic_cast<TextTool*>(m_activeTool.data())) {
            if (auto* textWidget =
                  dynamic_cast<TextWidget*>(m_toolWidget)) {
                textTool->setWrapWidth(textWidget->availableWidth());
            }
        }
    }
}

void CaptureWidget::hidePanelsExcept(QWidget* keep, bool includeUtility)
{
    // Colour / Hình / Bút panels share the same spot beside the
    // bar; opening one must close the others instead of stacking.
    // The utility panel only joins when a panel is opened
    // explicitly: refresh paths (updateStyleBar while editing a
    // size inside the utility panel) must not close it.
    if (m_styleBar && m_styleBar != keep) {
        m_styleBar->hide();
        if (m_styleBarForcedColor) {
            m_styleBarForcedColor = false;
            updateColorButton();
        }
    }
    if (m_shapePanel && m_shapePanel != keep) {
        m_shapePanel->hide();
    }
    if (m_penPanel && m_penPanel != keep) {
        m_penPanel->hide();
    }
    if (includeUtility && m_panel && m_panel != keep) {
        m_panel->hide();
    }
}

void CaptureWidget::showUtilityPanel()
{
    if (!m_panel) {
        return;
    }
    hidePanelsExcept(m_panel, true);
    m_panel->show();
    m_panel->raise();
    // Sync size range/value/enabled for the side panel being shown
    // (disabled with no tool / Move and no selected object).
    updateStyleBar();
}

void CaptureWidget::initStyleBar()
{
    // colour panel: white rounded card beside the tool bar, one
    // row of 4 colour dots (đỏ, xanh lá, xanh dương, đen) and a size
    // slider under it whose knob carries the current colour. Colour /
    // size go through setDrawColor()/toolSizeChanged(), so choices
    // persist (drawColor / per-tool size) for the next capture.
    m_styleBar = new QWidget(this);
    m_styleBar->setAttribute(Qt::WA_NoMousePropagation);
    m_styleBar->setObjectName(QStringLiteral("styleBar"));
    m_styleBar->setStyleSheet(QStringLiteral(
      "QWidget#styleBar { background-color: #FFFFFF;"
      " border: 1px solid #E1E4EA; border-radius: 10px; }"));
    auto* layout = new QVBoxLayout(m_styleBar);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(16);

    m_colorSection = new QWidget(m_styleBar);
    auto* colorRow = new QHBoxLayout(m_colorSection);
    colorRow->setContentsMargins(0, 0, 0, 0);
    colorRow->setSpacing(22);
    const QList<QColor> palette = { QColor(0xFF, 0x2E, 0x1F),
                                    QColor(0x79, 0xD7, 0x0F),
                                    QColor(0x1E, 0x40, 0xFF),
                                    QColor(0x00, 0x00, 0x00) };
    const QStringList paletteNames = { QStringLiteral("Đỏ"),
                                       QStringLiteral("Xanh lá"),
                                       QStringLiteral("Xanh dương"),
                                       QStringLiteral("Đen") };
    for (int i = 0; i < palette.size(); ++i) {
        const QColor c = palette.at(i);
        auto* swatch = new QPushButton(m_colorSection);
        swatch->setFixedSize(34, 34);
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setFocusPolicy(Qt::NoFocus);
        swatch->setToolTip(paletteNames.at(i));
        swatch->setProperty("swatchColor", c.name());
        connect(swatch, &QPushButton::clicked, this, [this, c]() {
            setDrawColor(c);
            updateStyleBar();
        });
        m_colorSwatches.append(swatch);
        colorRow->addWidget(swatch);
    }
    layout->addWidget(m_colorSection);

    m_sizeSlider = new QSlider(Qt::Horizontal, m_styleBar);
    m_sizeSlider->setRange(1, maxToolSize);
    m_sizeSlider->setSingleStep(1);
    m_sizeSlider->setPageStep(1);
    m_sizeSlider->setFocusPolicy(Qt::NoFocus);
    m_sizeSlider->setCursor(Qt::PointingHandCursor);
    m_sizeSlider->setFixedWidth(202);
    connect(m_sizeSlider, &QSlider::valueChanged, this, [this](int value) {
        emit toolSizeChanged(value);
    });
    layout->addWidget(m_sizeSlider);

    m_styleBar->adjustSize();
    m_styleBar->hide();
    makeChild(m_styleBar);
    connect(this, &CaptureWidget::colorChanged, this, [this]() {
        updateStyleBar();
    });
    connect(this, &CaptureWidget::toolSizeChanged, this, [this]() {
        updateStyleBar();
    });
}

void CaptureWidget::updateStyleBar()
{
    if (!m_styleBar) {
        return;
    }
    const CaptureTool::Type t = activeButtonToolType();
    // Only the four visible drawing tools get a detail panel; the
    // colour button can also force it open on the colour section.
    const bool drawingTool = t == CaptureTool::TYPE_TEXT ||
                             t == CaptureTool::TYPE_PENCIL ||
                             t == CaptureTool::TYPE_MARKER ||
                             t == CaptureTool::TYPE_RECTANGLE ||
                             t == CaptureTool::TYPE_ARROW ||
                             t == CaptureTool::TYPE_CIRCLE ||
                             t == CaptureTool::TYPE_DRAWER ||
                             t == CaptureTool::TYPE_CIRCLECOUNT ||
                             t == CaptureTool::TYPE_PIXELATE;
    // A selected object being edited gets the panel too, even with
    // no tool active; its type drives the slider scale.
    auto selectedObject = activeToolObject();
    const bool editingObject = selectedObject && !m_activeTool;
    const CaptureTool::Type sizeType =
      editingObject ? selectedObject->type() : t;
    const bool isPixelate = sizeType == CaptureTool::TYPE_PIXELATE;
    // Nothing to size with no tool / the Move tool and no selected
    // object: disable both sliders instead of letting a drag snap
    // back (style bar) or stick at a phantom size (side panel).
    const bool hasSizeTarget =
      editingObject || (t != CaptureTool::NONE &&
                        t != CaptureTool::TYPE_MOVESELECTION);
    if (m_sizeSlider) {
        m_sizeSlider->setEnabled(hasSizeTarget);
        // Resync value/range here, before the early return below
        // hides the bar for NONE/Move: onToolSizeChanged() relies on
        // updateStyleBar() to undo a rejected slider value, and the
        // resync further down never ran on that path, leaving the
        // hidden slider showing the rejected size. Signal-blocked
        // and the bar stays hidden, so nothing flashes.
        const QSignalBlocker blocker(m_sizeSlider);
        const int maxSize = isPixelate ? maxPixelateSize : maxToolSize;
        m_sizeSlider->setRange(1, maxSize);
        m_sizeSlider->setValue(qBound(1, currentToolSize(), maxSize));
    }
    if (m_sidePanel) {
        // Range first, then the real current size: emitting the
        // size before widening the range clamped it to the old
        // Che mờ max (8) and the panel kept showing 8.
        // onToolSizeChanged blocks its own signals, so this sync
        // never writes back into the object or a size bucket.
        m_sidePanel->setToolSizeRange(isPixelate ? maxPixelateSize
                                                 : maxToolSize);
        m_sidePanel->onToolSizeChanged(currentToolSize());
        m_sidePanel->setToolSizeEnabled(hasSizeTarget);
    }
    if ((!drawingTool && !m_styleBarForcedColor && !editingObject) ||
        !hasSelection()) {
        m_styleBar->hide();
        return;
    }
    // Colour row: always when forced open from the colour button,
    // otherwise for every drawing tool except Che mờ (no colour).
    m_colorSection->setVisible(m_styleBarForcedColor || !isPixelate);
    m_sizeSlider->setToolTip(isPixelate ? QStringLiteral("Mức mờ")
                                        : sizeType == CaptureTool::TYPE_TEXT
                                            ? QStringLiteral("Cỡ chữ")
                                            : QStringLiteral("Độ dày nét"));
    for (auto* swatch : m_colorSwatches) {
        const QColor c(swatch->property("swatchColor").toString());
        const bool selected = c.rgb() == m_context.color.rgb();
        swatch->setStyleSheet(
          QStringLiteral(
            "QPushButton { background-color: %1; border-radius: 17px;"
            " border: %2; }"
            "QPushButton:hover { border: 2px solid #999999; }")
            .arg(c.name(),
                 selected ? QStringLiteral("3px solid #333333")
                          : QStringLiteral("1px solid #E1E4EA")));
    }
    {
        const QSignalBlocker blocker(m_sizeSlider);
        // 1..30 for stroke/text/rectangle, 1..8 blur scale for Che mờ.
        const int maxSize = isPixelate ? maxPixelateSize : maxToolSize;
        m_sizeSlider->setRange(1, maxSize);
        m_sizeSlider->setValue(qBound(1, currentToolSize(), maxSize));
    }
    // Slider knob in the current colour, in the same compact style.
    const QColor knob = m_context.color.isValid() ? m_context.color
                                                   : QColor(0xFF, 0x2E, 0x1F);
    m_sizeSlider->setStyleSheet(
      QStringLiteral(
        "QSlider::groove:horizontal { height: 4px; border-radius: 2px;"
        " background-color: #E5E5E5; }"
        "QSlider::sub-page:horizontal { background-color: #CCCCCC;"
        " border-radius: 2px; }"
        "QSlider::handle:horizontal { width: 20px; height: 20px;"
        " margin: -8px 0; border-radius: 10px; background-color: %1;"
        " border: 2px solid #FFFFFF; }")
        .arg(knob.name()));
    m_styleBar->adjustSize();
    if (m_panel && m_panel->isVisible()) {
        // The utility panel is the open panel; refresh paths must
        // not stack the style bar over it.
        m_styleBar->hide();
        return;
    }
    // Detail panel beside the tool bar: selection leaning left -> panel
    // on the right (outside the vertical bar), leaning right -> panel
    // on the left; whichever side is preferred must still fit,
    // otherwise take the other side, then below/above as a last resort.
    // Never intentionally over the capture area or the bars.
    const QRect sel = m_selection->geometry();
    const QRect toolBar = m_buttonHandler->toolBarRect();
    const int gap = 10;
    const int w = m_styleBar->width();
    const int h = m_styleBar->height();
    const int rightEdge =
      toolBar.isValid() && toolBar.left() >= sel.right()
        ? toolBar.right() + 1
        : sel.right() + 1;
    const int leftEdge =
      toolBar.isValid() && toolBar.right() < sel.left() ? toolBar.left()
                                                        : sel.left();
    int x;
    int y = qBound(4, sel.top(), qMax(4, height() - h - 4));
    const bool preferRight = sel.center().x() <= width() / 2;
    const bool fitsRight = rightEdge + gap + w <= width() - 4;
    const bool fitsLeft = leftEdge - gap - w >= 4;
    if ((preferRight && fitsRight) || (!preferRight && !fitsLeft && fitsRight)) {
        x = rightEdge + gap;
    } else if (fitsLeft) {
        x = leftEdge - gap - w;
    } else {
        x = qBound(4, sel.left(), qMax(4, width() - w - 4));
        const QRect actionBar = m_buttonHandler->actionBarRect();
        y = (actionBar.isValid() ? actionBar.bottom() + 1
                                 : sel.bottom() + 1) +
            gap;
        if (y + h > height() - 4) {
            y = sel.top() - gap - h;
        }
        y = qBound(4, y, qMax(4, height() - h - 4));
    }
    m_styleBar->move(x, y);
    // Showing the colour panel closes Hình/Bút, whichever path
    // got here (button, shortcut, wheel, size/colour change): the
    // panels share one spot and must never stack.
    hidePanelsExcept(m_styleBar);
    m_styleBar->raise();
    m_styleBar->show();
}

void CaptureWidget::placePanelBesideBars(QWidget* panel)
{
    // Same side rules as the colour panel: beside the vertical bar,
    // preferred side by selection position, never over the capture
    // when a side fits; below/above only as a last resort.
    const QRect sel = m_selection->geometry();
    const QRect toolBar = m_buttonHandler->toolBarRect();
    const int gap = 10;
    const int w = panel->width();
    const int h = panel->height();
    const int rightEdge =
      toolBar.isValid() && toolBar.left() >= sel.right()
        ? toolBar.right() + 1
        : sel.right() + 1;
    const int leftEdge =
      toolBar.isValid() && toolBar.right() < sel.left() ? toolBar.left()
                                                        : sel.left();
    int x;
    int y = qBound(4, sel.top(), qMax(4, height() - h - 4));
    const bool preferRight = sel.center().x() <= width() / 2;
    const bool fitsRight = rightEdge + gap + w <= width() - 4;
    const bool fitsLeft = leftEdge - gap - w >= 4;
    if ((preferRight && fitsRight) || (!preferRight && !fitsLeft && fitsRight)) {
        x = rightEdge + gap;
    } else if (fitsLeft) {
        x = leftEdge - gap - w;
    } else {
        x = qBound(4, sel.left(), qMax(4, width() - w - 4));
        const QRect actionBar = m_buttonHandler->actionBarRect();
        y = (actionBar.isValid() ? actionBar.bottom() + 1
                                 : sel.bottom() + 1) +
            gap;
        if (y + h > height() - 4) {
            y = sel.top() - gap - h;
        }
        y = qBound(4, y, qMax(4, height() - h - 4));
    }
    panel->move(x, y);
}

void CaptureWidget::initShapePanel()
{
    // shape panel: one white row -- rectangle, arrow, circle,
    // line -- beside the vertical bar. These four tools live only
    // here; the bar keeps a single Hình button.
    m_shapePanel = new QWidget(this);
    m_shapePanel->setAttribute(Qt::WA_NoMousePropagation);
    m_shapePanel->setObjectName(QStringLiteral("shapePanel"));
    m_shapePanel->setStyleSheet(QStringLiteral(
      "QWidget#shapePanel { background-color: #FFFFFF;"
      " border: 1px solid #E1E4EA; border-radius: 10px; }"));
    auto* layout = new QHBoxLayout(m_shapePanel);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    const QList<QPair<CaptureTool::Type, QString>> shapes = {
        { CaptureTool::TYPE_RECTANGLE, QStringLiteral("Chữ nhật") },
        { CaptureTool::TYPE_ARROW, QStringLiteral("Mũi tên") },
        { CaptureTool::TYPE_CIRCLE, QStringLiteral("Tròn") },
        { CaptureTool::TYPE_DRAWER, QStringLiteral("Đường thẳng") },
        { CaptureTool::TYPE_CIRCLECOUNT, QStringLiteral("Đánh số") },
    };
    for (const auto& shape : shapes) {
        auto* button = new QPushButton(m_shapePanel);
        button->setFixedSize(56, 56);
        button->setIconSize(QSize(32, 32));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(shape.second);
        if (CaptureTool* tool = m_tools.value(shape.first)) {
            // Black glyph set on the white panel.
            button->setIcon(tool->icon(QColor(0xFF, 0xFF, 0xFF), true));
        }
        const CaptureTool::Type type = shape.first;
        connect(button, &QPushButton::clicked, this, [this, type]() {
            m_shapePanel->hide();
            chooseShape(type);
            updateStyleBar();
            setFocus();
        });
        m_shapePanelButtons[type] = button;
        layout->addWidget(button);
    }
    m_shapePanel->adjustSize();
    m_shapePanel->hide();
    makeChild(m_shapePanel);
    refreshShapePanel();
}

void CaptureWidget::refreshShapePanel()
{
    for (auto it = m_shapePanelButtons.constBegin();
         it != m_shapePanelButtons.constEnd();
         ++it) {
        const bool selected = it.key() == m_currentShape;
        it.value()->setStyleSheet(
          selected ? QStringLiteral(
                       "QPushButton { background-color: #E5F0FF;"
                       " border: 2px solid #0068FF; border-radius: 8px; }")
                   : QStringLiteral(
                       "QPushButton { background-color: #FFFFFF;"
                       " border: 1px solid #E1E4EA; border-radius: 8px; }"
                       "QPushButton:hover { background-color: #F2F5F9; }"));
    }
    // The bar button wears the chosen shape's white glyph.
    if (m_shapeBarButton) {
        if (CaptureTool* tool = m_tools.value(m_currentShape)) {
            m_shapeBarButton->setIconOverride(
              tool->icon(QColor(0x1A, 0x1A, 0x1A), true));
        }
    }
}

void CaptureWidget::toggleShapePanel()
{
    if (!m_shapePanel) {
        return;
    }
    if (m_shapePanel->isVisible()) {
        m_shapePanel->hide();
        updateStyleBar();
        return;
    }
    hidePanelsExcept(m_shapePanel, true);
    refreshShapePanel();
    m_shapePanel->adjustSize();
    placePanelBesideBars(m_shapePanel);
    m_shapePanel->raise();
    m_shapePanel->show();
}

void CaptureWidget::chooseShape(CaptureTool::Type type)
{
    m_currentShape = type;
    refreshShapePanel();
    CaptureToolButton* button = m_shapeToolButtons.value(type);
    if (!button) {
        return;
    }
    if (activeButtonToolType() != type) {
        setState(button);
    }
    // The visible Hình button carries the active highlight; the
    // hidden per-shape button is the actual active tool.
    if (m_shapeBarButton) {
        m_shapeBarButton->setActive(true);
    }
    updateStyleBar();
}

void CaptureWidget::initPenPanel()
{
    // Pen panel: one white row -- Bút vẽ, Highlight -- beside the
    // vertical bar, same look as the shape panel. Highlight (the
    // translucent marker) lives only here; the bar keeps a single
    // Bút button.
    m_penPanel = new QWidget(this);
    m_penPanel->setAttribute(Qt::WA_NoMousePropagation);
    m_penPanel->setObjectName(QStringLiteral("penPanel"));
    m_penPanel->setStyleSheet(QStringLiteral(
      "QWidget#penPanel { background-color: #FFFFFF;"
      " border: 1px solid #E1E4EA; border-radius: 10px; }"));
    auto* layout = new QHBoxLayout(m_penPanel);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    const QList<QPair<CaptureTool::Type, QString>> pens = {
        { CaptureTool::TYPE_PENCIL, QStringLiteral("Bút vẽ") },
        { CaptureTool::TYPE_MARKER, QStringLiteral("Highlight") },
    };
    for (const auto& pen : pens) {
        auto* button = new QPushButton(m_penPanel);
        button->setFixedSize(56, 56);
        button->setIconSize(QSize(32, 32));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(pen.second);
        if (CaptureTool* tool = m_tools.value(pen.first)) {
            // Black glyph set on the white panel.
            button->setIcon(tool->icon(QColor(0xFF, 0xFF, 0xFF), true));
        }
        const CaptureTool::Type type = pen.first;
        connect(button, &QPushButton::clicked, this, [this, type]() {
            m_penPanel->hide();
            choosePen(type);
            updateStyleBar();
            setFocus();
        });
        m_penPanelButtons[type] = button;
        layout->addWidget(button);
    }
    m_penPanel->adjustSize();
    m_penPanel->hide();
    makeChild(m_penPanel);
    refreshPenPanel();
}

void CaptureWidget::refreshPenPanel()
{
    for (auto it = m_penPanelButtons.constBegin();
         it != m_penPanelButtons.constEnd();
         ++it) {
        const bool selected = it.key() == m_currentPen;
        it.value()->setStyleSheet(
          selected ? QStringLiteral(
                       "QPushButton { background-color: #E5F0FF;"
                       " border: 2px solid #0068FF; border-radius: 8px; }")
                   : QStringLiteral(
                       "QPushButton { background-color: #FFFFFF;"
                       " border: 1px solid #E1E4EA; border-radius: 8px; }"
                       "QPushButton:hover { background-color: #F2F5F9; }"));
    }
    // The bar button wears the chosen pen's white glyph and name.
    if (m_penBarButton) {
        if (CaptureTool* tool = m_tools.value(m_currentPen)) {
            m_penBarButton->setIconOverride(
              tool->icon(QColor(0x1A, 0x1A, 0x1A), true));
        }
        m_penBarButton->setToolTip(
          m_currentPen == CaptureTool::TYPE_MARKER
            ? QStringLiteral("Highlight")
            : QStringLiteral("Bút vẽ"));
    }
}

void CaptureWidget::togglePenPanel()
{
    if (!m_penPanel) {
        return;
    }
    if (m_penPanel->isVisible()) {
        m_penPanel->hide();
        updateStyleBar();
        return;
    }
    hidePanelsExcept(m_penPanel, true);
    refreshPenPanel();
    m_penPanel->adjustSize();
    placePanelBesideBars(m_penPanel);
    m_penPanel->raise();
    m_penPanel->show();
}

void CaptureWidget::choosePen(CaptureTool::Type type)
{
    m_currentPen = type;
    refreshPenPanel();
    CaptureToolButton* button = m_penToolButtons.value(type);
    if (!button) {
        return;
    }
    if (activeButtonToolType() != type) {
        setState(button);
    }
    // The visible Bút button carries the active highlight; the
    // hidden Highlight button is the actual active tool. Pencil
    // and Highlight keep separate remembered sizes (drawThickness
    // vs drawMarkerSize, marker renders +14px wide translucent),
    // loaded by setState above.
    if (m_penBarButton) {
        m_penBarButton->setActive(true);
    }
    if (m_shapeBarButton) {
        m_shapeBarButton->setActive(false);
    }
    updateStyleBar();
}

void CaptureWidget::togglePanel()
{
    if (m_panel->isVisible()) {
        m_panel->hide();
        updateStyleBar();
    } else {
        showUtilityPanel();
    }
}

void CaptureWidget::childEnter()
{
    m_previewEnabled = false;
    updateTool(activeButtonTool());
}

void CaptureWidget::childLeave()
{
    m_previewEnabled = true;
    updateTool(activeButtonTool());
}

void CaptureWidget::setCaptureToolObjects(
  const CaptureToolObjects& captureToolObjects,
  const QRect& selectionGeometry)
{
    // Used for undo/redo. Restore the selection frame with the
    // objects when the step carries one, without re-clamping them
    // into the intermediate geometry.
    m_captureToolObjects = captureToolObjects;
    if (!selectionGeometry.isEmpty() && m_selection) {
        m_restoringSelectionGeometry = true;
        if (!m_suppressSelectionShowOnRestore) {
            m_selection->show();
        }
        m_selection->setGeometry(selectionGeometry);
        m_restoringSelectionGeometry = false;
        m_lastSelectionGeometry = selectionGeometry.normalized();
        m_context.selection = extendedRect(selectionGeometry);
        m_buttonHandler->updatePosition(m_selection->geometry());
        if (!m_suppressSelectionShowOnRestore) {
            m_buttonHandler->show();
        }
    }
    // No clamp here: undo/redo must restore the snapshot exactly.
    // Clamping steps without geometry dragged older objects into
    // a newer selection they never belonged to.
    drawToolsData();
    updateLayersPanel();
    drawObjectSelection();
    updateStyleBar();
}

void CaptureWidget::undo()
{
    flushSelectionChange();
    flushPendingObjectEdit();
    if (m_activeTool &&
        (m_activeTool->isChanged() || m_activeTool->editMode())) {
        // Remove selection on undo, at the same time commit current tool will
        // be called
        m_panel->setActiveLayer(-1);
    }

    // drawToolsData is called twice to update both previous and new regions
    // FIXME this is a temporary workaround
    drawToolsData();
    m_undoStack.undo();
    drawToolsData();
    updateLayersPanel();

    restoreCircleCountState();
}

void CaptureWidget::redo()
{
    flushSelectionChange();
    flushPendingObjectEdit();
    // drawToolsData is called twice to update both previous and new regions
    // FIXME this is a temporary workaround
    drawToolsData();
    m_undoStack.redo();
    drawToolsData();
    update();
    updateLayersPanel();

    restoreCircleCountState();
}

void CaptureWidget::cancel()
{
    if (m_activeButton != nullptr) {
        uncheckActiveTool();
    }
    if (m_panel) {
        m_panel->setActiveLayer(-1);
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
    if (m_colorPicker) {
        m_colorPicker->hide();
    }
    m_selectionHiddenWhileUnarmed = false;
    m_selection->hide();
    // Forget the cancelled frame entirely: leaving its geometry and
    // the context selection in place let a later double-click (or
    // Enter) export the cancelled region as if it still existed.
    m_selection->setGeometry(QRect());
    m_context.selection = QRect();
    emit m_selection->geometrySettled();
}

QRect CaptureWidget::extendedSelection() const
{
    if (m_selection == nullptr) {
        return {};
    }
    QRect r = m_selection->geometry();
    return extendedRect(r);
}

QRect CaptureWidget::extendedRect(const QRect& r) const
{
    return DprScaling::toDevicePixels(r,
                                      m_context.screenshot.devicePixelRatio());
}

QRect CaptureWidget::paddedUpdateRect(const QRect& r) const
{
    if (r.isNull()) {
        return r;
    } else {
        return r + QMargins(20, 20, 20, 20);
    }
}

void CaptureWidget::drawErrorMessage(const QString& msg, QPainter* painter)
{
    auto textRect = painter->fontMetrics().boundingRect(msg);
    int w = textRect.width(), h = textRect.height();
    textRect = {
        size().width() - w - 10, size().height() - h - 5, w + 100, h + 100
    };
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();

    if (!textRect.contains(QCursor::pos(currentScreen))) {
        QColor textColor(Qt::white);
        painter->setPen(textColor);
        painter->drawText(textRect, msg);
    }
}

void CaptureWidget::drawInactiveRegion(QPainter* painter)
{
    QColor overlayColor(0, 0, 0, m_opacity);
    painter->setBrush(overlayColor);
    QRect r;
    if (m_selection->isVisible()) {
        r = m_selection->geometry().normalized();
    }
    QRegion grey(rect());
    grey = grey.subtracted(r);

    painter->setClipRegion(grey);
    painter->drawRect(-1, -1, rect().width() + 1, rect().height() + 1);
}
