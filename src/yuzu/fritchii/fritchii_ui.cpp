// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/fritchii_ui.h"

#include <algorithm>
#include <array>
#include <map>
#include <string_view>
#include <vector>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QBuffer>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QImageReader>
#include <QLocale>
#include <QDialog>
#include <QEvent>
#include <QEventLoop>
#include <QPointer>
#include <QBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QToolButton>
#include <functional>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QPalette>
#include <QPixmap>
#include <QProxyStyle>
#include <QPushButton>
#include <QUrl>
#include <QScrollArea>
#include <QStyleFactory>

#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "frontend_common/profile_import.h"
#include "yuzu/fritchii/saves_window.h"
#include "yuzu/user_data_migration.h"
#include "common/logging.h"
#include "common/scm_rev.h"
#include "common/settings.h"
#include "core/core.h"
#include "qt_common/config/shared_translation.h"
#include "qt_common/qt_common.h"
#include "ui_main.h"
#ifdef HAS_RESHADE
#include "video_core/post_processing/fx_preset.h"
#endif

namespace FritchiiUi {
namespace {

// Graphite
const QColor Background{0x0c, 0x0d, 0x0f};
const QColor Raised{0x1a, 0x1c, 0x20};
const QColor Field{0x16, 0x18, 0x1b};
const QColor Button{0x1f, 0x22, 0x26};
const QColor Text{0xec, 0xec, 0xf1};
const QColor TextSecondary{0x9a, 0x9e, 0xa6};
const QColor TextDisabled{0x55, 0x5a, 0x63};
const QColor IconIdle{0x6b, 0x70, 0x79};
const QColor Accent{0xec, 0xec, 0xf1};
const QColor OnAccent{0x0c, 0x0d, 0x0f};

QPalette GraphitePalette() {
    QPalette p;
    p.setColor(QPalette::Window, Background);
    p.setColor(QPalette::WindowText, Text);
    p.setColor(QPalette::Base, Field);
    p.setColor(QPalette::AlternateBase, Raised);
    p.setColor(QPalette::Text, Text);
    p.setColor(QPalette::Button, Button);
    p.setColor(QPalette::ButtonText, Text);
    p.setColor(QPalette::BrightText, Text);
    p.setColor(QPalette::ToolTipBase, Button);
    p.setColor(QPalette::ToolTipText, Text);
    p.setColor(QPalette::PlaceholderText, IconIdle);
    p.setColor(QPalette::Highlight, Accent);
    p.setColor(QPalette::HighlightedText, OnAccent);
    p.setColor(QPalette::Link, Accent);
    p.setColor(QPalette::LinkVisited, Accent);
    p.setColor(QPalette::Light, QColor(0x30, 0x34, 0x3a));
    p.setColor(QPalette::Midlight, QColor(0x28, 0x2b, 0x31));
    p.setColor(QPalette::Mid, QColor(0x24, 0x27, 0x2c));
    p.setColor(QPalette::Dark, QColor(0x0c, 0x0d, 0x0f));
    p.setColor(QPalette::Shadow, QColor(0x05, 0x05, 0x06));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        p.setColor(QPalette::Disabled, role, TextDisabled);
    }
    return p;
}

/// Fusion without the always-on mnemonic underlines.
class GraphiteStyle final : public QProxyStyle {
public:
    GraphiteStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                  QStyleHintReturn* data) const override {
        if (hint == SH_UnderlineShortcut) {
            return 0;
        }
        return QProxyStyle::styleHint(hint, option, widget, data);
    }
};

QPixmap RenderSvg(QByteArray svg, const QColor& color, int px) {
    svg.replace("currentColor", color.name().toLatin1());
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    const qreal ratio = qApp->devicePixelRatio();
    reader.setScaledSize(QSize(px, px) * ratio);
    QPixmap pixmap = QPixmap::fromImage(reader.read());
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

void Rename(QAction* action, const QString& text) {
    if (action) {
        action->setText(text);
    }
}

} // namespace

namespace {
/// Calls `follow` whenever the watched widget changes size.
class ResizeFollower final : public QObject {
public:
    ResizeFollower(QObject* owner, std::function<void()> follow_)
        : QObject(owner), follow(std::move(follow_)) {}
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
            follow();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    std::function<void()> follow;
};

/// A lit rail button (Home, or Settings) goes dark while `dialog` covers its page, and lights
/// again when the page ends, unless another button lit meanwhile (Home clicked to leave it).
void DarkenWhileShown(QDialog* dialog, QToolButton* button, QWidget* rail) {
    button->setChecked(false);
    const QString own = dialog->property("cervinOwnRailItem").toString();
    QObject::connect(
        dialog, &QDialog::finished, button,
        [button, rail, own] {
            for (QToolButton* const other : rail->findChildren<QToolButton*>()) {
                if (other != button && other->isChecked() &&
                    (own.isEmpty() || other->property("cervinRailItem").toString() != own)) {
                    return;
                }
            }
            button->setChecked(true);
        },
        Qt::SingleShotConnection);
}

/// The Escape menu's slot (owner 2026-12-06): while set, a page over a game shows in it, beside
/// the menu, as a plain child of the menu's window (`g_slot_host`), at `g_page_slot` in its
/// coordinates. One window: as two windows over the game, one of them went wrong each time (the
/// translucent menu black with the page owned by it; with the page owned by the main window, the
/// room's view black and then a crash in Qt's flush, 2026-12-06).
QPointer<QWidget> g_slot_host;
QRect g_page_slot;
std::function<void()> g_page_slot_closed;

/// The ShowAsPage pages in the slot (shown or not).
std::vector<QDialog*> SlotPages() {
    std::vector<QDialog*> pages;
    if (g_slot_host == nullptr) {
        return pages;
    }
    for (QDialog* const dialog :
         g_slot_host->findChildren<QDialog*>(Qt::FindDirectChildrenOnly)) {
        if (dialog->property("cervinPage").toBool()) {
            pages.push_back(dialog);
        }
    }
    return pages;
}

/// A page beside the rail (or under the bar) over the whole central area: in it, or over it on
/// screen when the page is a window of its own (ShowAsPage over a game).
void PlacePage(QWidget* page, QWidget* area) {
    if (g_slot_host != nullptr && page->parentWidget() == g_slot_host) {
        page->setGeometry(g_page_slot);
        page->raise();
        return;
    }
    QWidget* const rail = area->findChild<QWidget*>(QStringLiteral("FritchiiRail"));
    // The rail is a bar on top (Home::MakeRail), or the column on the left without Qt Quick.
    const bool shown = rail != nullptr && rail->isVisible();
    const bool on_top = shown && rail->property("cervinTopBar").toBool();
    const int left = shown && !on_top ? rail->geometry().right() + 1 : 0;
    const int top = on_top ? rail->height() : 0;
    QRect rect(left, top, (std::max)(0, area->width() - left),
               (std::max)(0, area->height() - top));
    if (page->isWindow() && page->property("cervinSidePanel").toBool()) {
        // Over a game, a side page (the room) keeps to the right and leaves the game in view
        // (owner 2026-12-06: the room over the whole game was confusing).
        // Never under what its header and rows need: a narrower geometry is pushed back to the
        // minimum and the panel would run past the window's right edge.
        const int width = (std::max)((std::clamp)(area->width() * 34 / 100, 420, 560),
                                     page->minimumSizeHint().width());
        rect = QRect((std::max)(left, area->width() - width), 0, (std::min)(width, rect.width()),
                     area->height());
    }
    if (page->isWindow()) {
        rect.moveTopLeft(area->mapToGlobal(rect.topLeft()));
    }
    page->setGeometry(rect);
    page->raise();
}

/// A native child window (the game's render surface) shows in `area`, other than `except`.
/// Cervin's own bar and pages do not count: Qt gives them a native window too, as neighbours of
/// one (2026-12-27: Multiplayer opened from the home screen came up as a window of its own).
bool NativeSurfaceShown(QWidget* area, const QWidget* except) {
    const auto ours = [area](const QWidget* widget) {
        for (; widget != nullptr && widget != area; widget = widget->parentWidget()) {
            if (widget->objectName() == QStringLiteral("CervinPages") ||
                widget->objectName() == QStringLiteral("FritchiiRail") ||
                widget->property("cervinPage").toBool()) {
                return true;
            }
        }
        return false;
    };
    for (QWidget* const child : area->findChildren<QWidget*>()) {
        if (child != except && child->testAttribute(Qt::WA_NativeWindow) &&
            child->isVisible() && !except->isAncestorOf(child) && !ours(child)) {
            return true;
        }
    }
    return false;
}
} // namespace

bool EmbedInMainWindow(QDialog* dialog, const char* rail_item) {
    if (!Enabled() || dialog == nullptr || dialog->parentWidget() == nullptr) {
        return false;
    }
    auto* const main = qobject_cast<QMainWindow*>(dialog->parentWidget()->window());
    QWidget* const area = main != nullptr ? main->centralWidget() : nullptr;
    if (area == nullptr) {
        return false;
    }
    QWidget* const rail = area->findChild<QWidget*>(QStringLiteral("FritchiiRail"));
    dialog->setParent(area, Qt::Widget);
    dialog->setAttribute(Qt::WA_StyledBackground);
    dialog->setAutoFillBackground(true);
    dialog->setMinimumSize(0, 0);
    const auto place = [dialog, area] { PlacePage(dialog, area); };
    place();
    auto* const follower = new ResizeFollower(dialog, place);
    area->installEventFilter(follower);
    if (rail != nullptr) {
        // The home screen has no bar: it shows once the page's button lights, just below.
        rail->installEventFilter(follower);
        // Library, Help, Menu (and Settings again): back to the library, as Cancel.
        for (QToolButton* const button : rail->findChildren<QToolButton*>()) {
            // Not the page's own button (owner 2026-11-30): Multiplayer clicked again showed its
            // page, and this closed it at once, so the page never came back after the first time.
            QObject::connect(button, &QToolButton::clicked, dialog, [dialog, button] {
                const QString own = dialog->property("cervinOwnRailItem").toString();
                if (own.isEmpty() || button->property("cervinRailItem").toString() != own) {
                    dialog->reject();
                }
            });
            const QString item = button->property("cervinRailItem").toString();
            if (button->isChecked() &&
                (rail_item == nullptr || item != QLatin1String(rail_item))) {
                // The page covers Home (or Settings): its button goes dark until the page ends.
                DarkenWhileShown(dialog, button, rail);
            } else if (rail_item != nullptr && item == QLatin1String(rail_item)) {
                const bool was_checkable = button->isCheckable();
                button->setCheckable(true);
                button->setChecked(true);
                QObject::connect(dialog, &QDialog::finished, button, [button, was_checkable] {
                    button->setChecked(false);
                    button->setCheckable(was_checkable);
                });
            }
        }
    }
    return true;
}

bool ShowAsPage(QDialog* dialog, const char* rail_item) {
    if (!Enabled() || dialog == nullptr) {
        return false;
    }
    if (rail_item != nullptr) {
        dialog->setProperty("cervinOwnRailItem", QString::fromLatin1(rail_item));
    }
    if (!dialog->property("cervinPage").toBool()) {
        auto* const main = dialog->parentWidget() != nullptr
                               ? qobject_cast<QMainWindow*>(dialog->parentWidget()->window())
                               : nullptr;
        QWidget* const area = main != nullptr ? main->centralWidget() : nullptr;
        if (area == nullptr || !EmbedInMainWindow(dialog, nullptr)) {
            return false;
        }
        dialog->setProperty("cervinPage", true);
        dialog->setProperty("cervinPageArea", QVariant::fromValue<QObject*>(area));
        dialog->setWindowModality(Qt::NonModal);
        // Over a game the page is a frameless window of its own (below): follow the main window
        // when it moves, too.
        main->installEventFilter(new ResizeFollower(dialog, [dialog, area] {
            if (dialog->isWindow() && dialog->isVisible()) {
                PlacePage(dialog, area);
            }
        }));
        // No title bar any more: a header row of its own on top of the page (owner 2026-11-29:
        // a close cross in the top right corner sat under Cervin's own and was taken for it).
        // Back on the left closes the page, the title follows the window title (or
        // SetPageHeading), the page's own buttons (property "cervinPageActions") go right.
        if (auto* const box = qobject_cast<QBoxLayout*>(dialog->layout())) {
            auto* header = new QWidget(dialog);
            header->setObjectName(QStringLiteral("CervinPageHeader"));
            auto* row = new QHBoxLayout(header);
            row->setContentsMargins(0, 0, 0, 4);
            row->setSpacing(16);
            auto* back = new QPushButton(Icon(QStringLiteral("chevron-left"), 18),
                                         QObject::tr("Back"), header);
            back->setObjectName(QStringLiteral("CervinPageBack"));
            back->setCursor(Qt::PointingHandCursor);
            back->setAutoDefault(false);
            QObject::connect(back, &QPushButton::clicked, dialog, &QDialog::reject);
            row->addWidget(back);
            auto* titles = new QVBoxLayout;
            titles->setSpacing(2);
            auto* title = new QLabel(header);
            title->setObjectName(QStringLiteral("CervinPageTitle"));
            auto* subtitle = new QLabel(header);
            subtitle->setObjectName(QStringLiteral("CervinPageSubtitle"));
            titles->addWidget(title);
            titles->addWidget(subtitle);
            row->addLayout(titles, 1);
            if (auto* const actions =
                    qobject_cast<QWidget*>(dialog->property("cervinPageActions").value<QObject*>())) {
                row->addWidget(actions);
            }
            box->insertWidget(0, header);
            box->setContentsMargins(28, 20, 28, 24);
            box->setSpacing(16);
            const auto heading = [dialog, title, subtitle] {
                const QString own = dialog->property("cervinPageTitle").toString();
                title->setText(own.isEmpty() ? dialog->windowTitle() : own);
                const QString sub = dialog->property("cervinPageSubtitle").toString();
                subtitle->setText(sub);
                subtitle->setVisible(!sub.isEmpty());
            };
            heading();
            QObject::connect(dialog, &QWidget::windowTitleChanged, title, heading);
        } else {
            // A layout without rows: a close button kept in the top left corner.
            auto* close = new QToolButton(dialog);
            close->setObjectName(QStringLiteral("CervinPageClose"));
            close->setText(QStringLiteral("‹"));
            close->setToolTip(QObject::tr("Back"));
            close->setCursor(Qt::PointingHandCursor);
            close->setAutoRaise(true);
            close->setFixedSize(32, 32);
            close->move(8, 8);
            QObject::connect(close, &QToolButton::clicked, dialog, &QDialog::reject);
        }
    }
    auto* const area = qobject_cast<QWidget*>(dialog->property("cervinPageArea").value<QObject*>());
    if (area == nullptr) {
        return false;
    }
    // The game draws into a native child window, which covers the plain widgets of the window
    // whatever their order (and a native page was not repainted when shown again): while a game
    // shows, the page is a frameless window over the game, closed by the player; otherwise a page
    // in the main window. A page still open in the main window when a game started counts as
    // shown but is under the game (owner 2026-12-06: the room could not be brought back).
    const bool over_game = NativeSurfaceShown(area, dialog);
    const bool in_slot = over_game && g_slot_host != nullptr && !g_page_slot.isEmpty();
    QWidget* const owner = in_slot ? g_slot_host.data() : over_game ? area->window() : area;
    const bool as_window = over_game && !in_slot;
    if (!dialog->isVisible() || as_window != dialog->isWindow() ||
        dialog->parentWidget() != owner || in_slot) {
        if (as_window != dialog->isWindow() || dialog->parentWidget() != owner) {
            dialog->setParent(owner, as_window ? (Qt::Tool | Qt::FramelessWindowHint) : Qt::Widget);
            dialog->setWindowModality(Qt::NonModal);
        }
        PlacePage(dialog, area);
        if (auto* const back = dialog->findChild<QPushButton*>(QStringLiteral("CervinPageBack"))) {
            const bool in_game = QtCommon::system != nullptr && QtCommon::system->IsPoweredOn();
            // In the Escape menu's slot, Back goes back to the menu.
            back->setText(in_game && !in_slot ? QObject::tr("Back to game") : QObject::tr("Back"));
        }
    }
    if (in_slot && dialog->property("cervinSidePanel").toBool()) {
        // The room replaces the rooms (and the form that made it) in the slot: its Back goes
        // back to the menu, not to the list.
        for (QDialog* const other : SlotPages()) {
            if (other != dialog && other->isVisible()) {
                other->reject();
            }
        }
    }
    if (in_slot && !dialog->property("cervinSlotWatch").toBool()) {
        dialog->setProperty("cervinSlotWatch", true);
        QObject::connect(dialog, &QDialog::finished, dialog, [] {
            if (!g_page_slot.isEmpty() && g_page_slot_closed) {
                g_page_slot_closed();
            }
        });
    }
    // Light the rail's button (and darken the library's) each time the page comes up.
    QWidget* const rail =
        area != nullptr ? area->findChild<QWidget*>(QStringLiteral("FritchiiRail")) : nullptr;
    if (rail != nullptr && !dialog->isVisible()) {
        for (QToolButton* const button : rail->findChildren<QToolButton*>()) {
            const QString item = button->property("cervinRailItem").toString();
            if (button->isChecked() &&
                (rail_item == nullptr || item != QLatin1String(rail_item))) {
                DarkenWhileShown(dialog, button, rail);
            } else if (rail_item != nullptr && item == QLatin1String(rail_item)) {
                const bool was_checkable = button->isCheckable();
                button->setCheckable(true);
                button->setChecked(true);
                QObject::connect(
                    dialog, &QDialog::finished, button,
                    [button, was_checkable] {
                        button->setChecked(false);
                        button->setCheckable(was_checkable);
                    },
                    Qt::SingleShotConnection);
            }
        }
    }
    dialog->show();
    dialog->raise();
    dialog->setFocus();
    return true;
}

void SetPageSlot(QWidget* host, const QRect& rect, std::function<void()> closed) {
    if (host == nullptr || rect.isEmpty()) {
        // The menu went away: so do the pages it showed, given back to the main window as the
        // frameless windows they are over a game (hidden, so no window shows for them now).
        const std::vector<QDialog*> pages = SlotPages();
        g_page_slot = {};
        g_page_slot_closed = nullptr;
        for (QDialog* const page : pages) {
            if (page->isVisible()) {
                page->reject();
            }
            if (auto* const area =
                    qobject_cast<QWidget*>(page->property("cervinPageArea").value<QObject*>())) {
                page->setParent(area->window(), Qt::Tool | Qt::FramelessWindowHint);
            }
        }
        g_slot_host = nullptr;
        return;
    }
    g_slot_host = host;
    g_page_slot = rect;
    if (closed) {
        g_page_slot_closed = std::move(closed);
    }
    for (QDialog* const page : SlotPages()) {
        if (page->geometry() != rect) {
            page->setGeometry(rect);
        }
    }
}

bool SlotOpen() {
    return g_slot_host != nullptr && !g_page_slot.isEmpty();
}

bool PageInSlot() {
    for (QDialog* const page : SlotPages()) {
        if (page->isVisible()) {
            return true;
        }
    }
    return false;
}

void SetPageHeading(QDialog* dialog, const QString& title, const QString& subtitle) {
    if (dialog == nullptr) {
        return;
    }
    dialog->setProperty("cervinPageTitle", title);
    dialog->setProperty("cervinPageSubtitle", subtitle);
    if (auto* const label = dialog->findChild<QLabel*>(QStringLiteral("CervinPageTitle"))) {
        label->setText(title.isEmpty() ? dialog->windowTitle() : title);
    }
    if (auto* const label = dialog->findChild<QLabel*>(QStringLiteral("CervinPageSubtitle"))) {
        label->setText(subtitle);
        label->setVisible(!subtitle.isEmpty());
    }
}

int ExecInMainWindow(QDialog* dialog, const char* rail_item) {
    if (!EmbedInMainWindow(dialog, rail_item)) {
        return dialog->exec();
    }
    dialog->setWindowModality(Qt::NonModal);
    dialog->setAttribute(Qt::WA_ShowModal, false);
    QEventLoop loop;
    int result = QDialog::Rejected;
    QObject::connect(dialog, &QDialog::finished, &loop, [&result, &loop](int code) {
        result = code;
        loop.quit();
    });
    dialog->show();
    dialog->raise();
    if (dialog->isWindow()) {
        dialog->activateWindow(); // over a game: the keys go to it, not to the game
    }
    dialog->setFocus();
    loop.exec(QEventLoop::DialogExec);
    return result;
}

bool Enabled() {
    static const bool enabled = [] {
        if (qEnvironmentVariableIntValue("FRITCHII_CLASSIC_UI") != 0) {
            return false;
        }
        return std::string_view{Common::g_build_name} == "Fritchii";
    }();
    return enabled;
}

bool ApplyTheme() {
    if (!Enabled()) {
        return false;
    }
    static bool once = false;
    if (!once) {
        once = true;
        QFontDatabase::addApplicationFont(QStringLiteral(":/fritchii/fonts/Inter-Regular.ttf"));
        QFontDatabase::addApplicationFont(QStringLiteral(":/fritchii/fonts/Inter-Medium.ttf"));
        QApplication::setStyle(new GraphiteStyle);
    }
    QFont font(QStringLiteral("Inter"));
    font.setPixelSize(14);
    QApplication::setFont(font);
    QApplication::setPalette(GraphitePalette());
    // Folder and refresh icons come from the dark icon set.
    QIcon::setThemeName(QStringLiteral("colorful_dark"));

    QFile qss(QStringLiteral(":/fritchii/style.qss"));
    if (qss.open(QFile::ReadOnly | QFile::Text)) {
        qApp->setStyleSheet(QString::fromUtf8(qss.readAll()));
    }
    return true;
}

QIcon IconTinted(const QString& name, const QColor& color, int px) {
    QFile file(QStringLiteral(":/fritchii/icons/%1.svg").arg(name));
    if (!file.open(QFile::ReadOnly)) {
        return {};
    }
    return QIcon(RenderSvg(file.readAll(), color, px));
}

QIcon Icon(const QString& name, int px) {
    QFile file(QStringLiteral(":/fritchii/icons/%1.svg").arg(name));
    if (!file.open(QFile::ReadOnly)) {
        return {};
    }
    const QByteArray svg = file.readAll();
    QIcon icon;
    const QPixmap idle = RenderSvg(svg, IconIdle, px);
    const QPixmap hover = RenderSvg(svg, Text, px);
    const QPixmap on = RenderSvg(svg, Accent, px);
    icon.addPixmap(idle, QIcon::Normal, QIcon::Off);
    icon.addPixmap(hover, QIcon::Active, QIcon::Off);
    icon.addPixmap(on, QIcon::Normal, QIcon::On);
    icon.addPixmap(on, QIcon::Active, QIcon::On);
    return icon;
}

QIcon Glyph(const QString& name, unsigned rgb, int px) {
    QFile file(QStringLiteral(":/fritchii/icons/%1.svg").arg(name));
    if (!file.open(QFile::ReadOnly)) {
        return {};
    }
    return QIcon(RenderSvg(file.readAll(), QColor::fromRgb(rgb), px));
}

void RestructureMenus(Ui::MainWindow& ui, QMainWindow& window, const MenuHooks& hooks) {
    // Cervin: the "FritchiiUi" context lupdate files these under (QObject::tr looked in
    // "QObject" and left "Game" and "Advanced" in English).
    const auto tr = [](const char* text) { return QCoreApplication::translate("FritchiiUi", text); };

    // File: open, install, folders, settings, exit.
    ui.menuOpen_Eden_Folders->removeAction(ui.action_Log_Folder);
    QMenu* file = ui.menu_File;
    file->clear();
    file->addAction(ui.action_Load_File);
    file->addAction(ui.action_Load_Folder);
    file->addMenu(ui.menu_recent_files);
    file->addSeparator();
    file->addAction(ui.action_Install_File_NAND);
    file->addSeparator();
    file->addMenu(ui.menuOpen_Eden_Folders);
    file->addSeparator();
    file->addAction(ui.action_Configure);
    file->addSeparator();
    file->addAction(ui.action_Exit);

    // Game (was Emulation): pause, stop, restart, shaders, game settings.
    ui.menu_Emulation->setTitle(tr("&Game"));
    ui.menu_Emulation->removeAction(ui.action_Configure);

    // View: window, bars, game list, window size, effects, debugging.
    QMenu* view = ui.menu_View;
    view->clear();
    view->addAction(ui.action_Fullscreen);
    view->addAction(ui.action_Single_Window_Mode);
    view->addSeparator();
    view->addAction(ui.action_Show_Performance_Overlay);
    view->addAction(ui.action_Show_Frame_Times);
    view->addAction(ui.action_Show_Status_Bar);
    view->addAction(ui.action_Show_Filter_Bar);
    view->addSeparator();
    ui.menu_Game_List_Mode->addSeparator();
    ui.menu_Game_List_Mode->addMenu(ui.menuGame_Icon_Size);
    ui.menu_Game_List_Mode->addAction(ui.action_Show_Game_Name);
    view->addMenu(ui.menu_Game_List_Mode);
    view->addMenu(ui.menu_Reset_Window_Size);
    view->addSeparator();
    view->addAction(ui.action_Post_Processing_Shaders);
    view->addMenu(ui.menu_View_Debugging);

    // Tools: setup tools first; Amiibo; rarely used things under Advanced.
    QMenu* tools = ui.menu_Tools;
    tools->clear();
    tools->addAction(ui.action_Install_Keys);
    tools->addMenu(ui.menuInstall_Firmware);
    tools->addAction(ui.action_Verify_installed_contents);
    tools->addAction(ui.action_Data_Manager);
    tools->addSeparator();
    tools->addAction(ui.action_Capture_Screenshot);
    tools->addMenu(ui.menu_Create_Shortcuts);
    tools->addSeparator();
    QMenu* amiibo = ui.menu_cabinet_applet;
    QAction* first_cabinet = amiibo->actions().value(0);
    amiibo->insertAction(first_cabinet, ui.action_Load_Amiibo);
    amiibo->insertSeparator(first_cabinet);
    tools->addMenu(amiibo);
    QMenu* advanced = new QMenu(tr("Ad&vanced"), tools);
    advanced->addMenu(ui.menu_Applets);
    advanced->addMenu(ui.menuTAS);
    advanced->addSeparator();
    advanced->addAction(ui.action_Enable_Overlay_Applet);
    tools->addMenu(advanced);
    ui.menubar->removeAction(ui.menu_Multiplayer->menuAction());

    // Help: the log first; the original mods page leaves the menu.
    auto* export_log = new QAction(tr("&Export Log..."), &window);
    QObject::connect(export_log, &QAction::triggered, &window, hooks.export_log);
    ui.menu_Help->removeAction(ui.action_Open_Mods_Page);
    QAction* first_help = ui.menu_Help->actions().value(0);
    auto* whats_new = new QAction(tr("What's &New"), &window);
    QObject::connect(whats_new, &QAction::triggered, &window, hooks.whats_new);
    auto* delete_cache = new QAction(tr("&Delete Shader Cache..."), &window);
    QObject::connect(delete_cache, &QAction::triggered, &window, hooks.delete_shader_cache);
    ui.menu_Help->insertAction(first_help, export_log);
    ui.menu_Help->insertAction(first_help, ui.action_Log_Folder);
    ui.menu_Help->insertAction(first_help, delete_cache);
    ui.menu_Help->insertSeparator(first_help);
    ui.menu_Help->insertAction(first_help, whats_new);
    // Cervin: no Discord or Donate entries. Fritchii's opened its own Discord server and Frizti's
    // donation page, which are not Cervin's.
    // v5.8.1: copy a profile again after the first launch's automatic import (a player whose
    // newest saves were in Lichii 150+'s folder got the older eden copy).
    auto* copy_data = new QAction(tr("&Copy Data from Eden or Lichii..."), &window);
    QObject::connect(copy_data, &QAction::triggered, &window, [&window] { CopyDataFromOldFolder(window); });
    ui.menu_Help->insertAction(first_help, copy_data);
    // v5.8.3: export, import and copy saves between Fritchii, Eden and Lichii.
    auto* saves = new QAction(tr("Sa&ves..."), &window);
    QObject::connect(saves, &QAction::triggered, &window, [&window] {
        ShowSavesWindow(&window,
                        [] { return QtCommon::system && QtCommon::system->IsPoweredOn(); });
    });
    ui.menu_Help->insertAction(copy_data, saves);

    // Plain names.
    ui.menu_recent_files->setTitle(tr("Open &Recent"));
    ui.menuOpen_Eden_Folders->setTitle(tr("Open &Folder"));
    ui.menu_Game_List_Mode->setTitle(tr("Game &List"));
    ui.menuGame_Icon_Size->setTitle(tr("&Icon Size"));
    ui.menu_Reset_Window_Size->setTitle(tr("&Window Size"));
    ui.menu_Create_Shortcuts->setTitle(tr("Create &Shortcut"));
    Rename(ui.action_Load_File, tr("&Open Game..."));
    Rename(ui.action_Load_Folder, tr("Open &Extracted Game..."));
    Rename(ui.action_Install_File_NAND, tr("&Install Update or DLC..."));
    Rename(ui.action_Configure, tr("&Settings..."));
    Rename(ui.action_Configure_Current_Game, tr("Game &Settings..."));
    Rename(ui.action_Root_Data_Folder, tr("&Data"));
    Rename(ui.action_NAND_Folder, tr("&NAND"));
    Rename(ui.action_SDMC_Folder, tr("&SD Card"));
    Rename(ui.action_Mod_Folder, tr("&Mods"));
    Rename(ui.action_Log_Folder, tr("Open &Log Folder"));
    Rename(ui.action_Reset_Window_Size_720, tr("&720p"));
    Rename(ui.action_Reset_Window_Size_900, tr("&900p"));
    Rename(ui.action_Reset_Window_Size_1080, tr("&1080p"));
    Rename(ui.action_Tree_View, tr("&List"));
    Rename(ui.action_Grid_View, tr("&Grid"));
    Rename(ui.action_Carousel_View, tr("&Carousel"));
    Rename(ui.action_Show_Game_Name, tr("Show Game &Names"));
    Rename(ui.action_Show_Performance_Overlay, tr("&Performance Overlay"));
    Rename(ui.action_Show_Frame_Times, tr("Overlay &Frame Times"));
    Rename(ui.action_Show_Status_Bar, tr("&Status Bar"));
    Rename(ui.action_Show_Filter_Bar, tr("Search &Bar"));
    Rename(ui.action_Single_Window_Mode, tr("Single &Window"));
    Rename(ui.action_Enable_Overlay_Applet, tr("&Overlay Display Applet"));
    Rename(ui.action_Data_Manager, tr("&Data Manager..."));
    Rename(ui.action_Capture_Screenshot, tr("Take &Screenshot"));
    Rename(ui.action_Load_Amiibo, tr("&Load or Remove Amiibo..."));
    Rename(ui.action_Firmware_From_Folder, tr("From &Folder..."));
    Rename(ui.action_Firmware_From_ZIP, tr("From &ZIP..."));
    Rename(ui.action_About, tr("&About Cervin"));
    Rename(ui.action_Eden_Dependencies, tr("&Open-Source Components"));
}

QPushButton* MakeGraphicsButton(QWidget* parent, GraphicsHooks hooks) {
    auto* button = new QPushButton(QObject::tr("GRAPHICS"), parent);
    button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    button->setFocusPolicy(Qt::NoFocus);

    QObject::connect(button, &QPushButton::clicked, button, [button, hooks] {
        QMenu menu(button);
        const auto add_choices = [&menu, &hooks](const QString& title, const auto& texts,
                                                 auto current, auto apply, bool enabled) {
            QMenu* sub = menu.addMenu(title);
            sub->setEnabled(enabled);
            auto* group = new QActionGroup(sub);
            for (const auto& [value, text] : texts) {
                QAction* action = sub->addAction(text);
                action->setCheckable(true);
                action->setChecked(value == current);
                group->addAction(action);
                QObject::connect(action, &QAction::triggered, sub, [apply, value = value, hooks] {
                    apply(value);
                    hooks.refresh();
                });
            }
        };

        std::map<Settings::RendererBackend, QString> renderers;
        for (const auto& [backend, text] : ConfigurationShared::renderer_backend_texts_map) {
            if (backend != Settings::RendererBackend::Null) {
                renderers.emplace(backend, text);
            }
        }
        add_choices(
            QObject::tr("&Renderer"), renderers, Settings::values.renderer_backend.GetValue(),
            [](Settings::RendererBackend backend) {
                Settings::values.renderer_backend.SetValue(backend);
            },
            !hooks.renderer_locked());
        add_choices(
            QObject::tr("GPU &Accuracy"), ConfigurationShared::gpu_accuracy_texts_map,
            Settings::values.gpu_accuracy.GetValue(),
            [](Settings::GpuAccuracy accuracy) {
                Settings::values.gpu_accuracy.SetValue(accuracy);
                QtCommon::system->ApplySettings();
            },
            true);
        add_choices(
            QObject::tr("Upscaling &Filter"), ConfigurationShared::scaling_filter_texts_map,
            Settings::values.scaling_filter.GetValue(),
            [](Settings::ScalingFilter filter) { Settings::values.scaling_filter.SetValue(filter); },
            true);
        add_choices(
            QObject::tr("Anti-&Aliasing"), ConfigurationShared::anti_aliasing_texts_map,
            Settings::values.anti_aliasing.GetValue(),
            [](Settings::AntiAliasing mode) { Settings::values.anti_aliasing.SetValue(mode); },
            true);
#ifdef HAS_RESHADE
        QMenu* effects = menu.addMenu(QObject::tr("&Effects"));
        auto* effects_group = new QActionGroup(effects);
        const bool fx_on = Settings::values.post_shader_enabled.GetValue();
        const std::string active = VideoCore::GetActiveFxPreset();
        QAction* off = effects->addAction(QObject::tr("Off"));
        off->setCheckable(true);
        off->setChecked(!fx_on);
        effects_group->addAction(off);
        QObject::connect(off, &QAction::triggered, effects, [hooks] {
            Settings::values.post_shader_enabled.SetValue(false);
            hooks.refresh();
        });
        for (const auto& preset : VideoCore::GetFxPresetCatalog()) {
            QAction* action = effects->addAction(QString::fromStdString(preset.name));
            action->setCheckable(true);
            action->setChecked(fx_on && preset.name == active);
            effects_group->addAction(action);
            QObject::connect(action, &QAction::triggered, effects, [name = preset.name, hooks] {
                VideoCore::ApplyFxPreset(name);
                Settings::values.post_shader_enabled.SetValue(true);
                hooks.refresh();
            });
        }
        if (hooks.open_effects) {
            effects->addSeparator();
            effects->addAction(QObject::tr("Configure Effects..."), effects, hooks.open_effects);
        }
#endif
        menu.addSeparator();
        menu.addAction(QObject::tr("More Settings..."), &menu, hooks.open_settings);

        const QSize size = menu.sizeHint();
        menu.exec(button->mapToGlobal(QPoint(0, -size.height())));
    });
    return button;
}

QWidget* SettingsPage(QWidget* page) {
    if (!Enabled() || !page) {
        return page;
    }
    // One scroll area per page, kept on the page (it lives as long as the page's dialog).
    if (auto* area = qobject_cast<QScrollArea*>(page->property("FritchiiScroll").value<QObject*>())) {
        return area;
    }
    auto* area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    area->setWidget(page);
    area->setAccessibleName(page->accessibleName());
    page->setProperty("FritchiiScroll", QVariant::fromValue<QObject*>(area));
    return area;
}

const char* LoadingBarStyle() {
    return R"(
QProgressBar {
  background-color: rgba(255, 255, 255, 30);
  border: none;
  border-radius: 3px;
  max-height: 6px;
}
QProgressBar::chunk {
  background-color: #ececf1;
  border-radius: 3px;
})";
}

namespace {
constexpr int KeptSettingsBackups = 10;
constexpr const char* BackupFolderFormat = "yyyy-MM-dd HHmmss";

QString ConfigDirPath() {
    return QString::fromStdString(Common::FS::PathToUTF8String(
        Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir)));
}

bool CopyDirFiles(const QString& from, const QString& to) {
    const QDir source(from);
    if (!source.exists()) {
        return true;
    }
    if (!QDir().mkpath(to)) {
        return false;
    }
    bool ok = true;
    for (const QString& name : source.entryList(QDir::Files)) {
        QFile::remove(QDir(to).filePath(name));
        ok &= QFile::copy(source.filePath(name), QDir(to).filePath(name));
    }
    return ok;
}
} // namespace

QString BackupSettings() {
    const QDir config(ConfigDirPath());
    const QString folder =
        config.filePath(QStringLiteral("backups/") +
                        QDateTime::currentDateTime().toString(QString::fromLatin1(BackupFolderFormat)));
    if (!QDir().mkpath(folder)) {
        LOG_WARNING(Frontend, "Settings backup: cannot create {}", folder.toStdString());
        return {};
    }
    bool ok = true;
    for (const QString name : {QStringLiteral("qt-config.ini"), QStringLiteral("frizti.ini")}) {
        if (config.exists(name)) {
            ok &= QFile::copy(config.filePath(name), QDir(folder).filePath(name));
        }
    }
    ok &= CopyDirFiles(config.filePath(QStringLiteral("custom")),
                       QDir(folder).filePath(QStringLiteral("custom")));
    LOG_INFO(Frontend, "Settings backup {}: {}", folder.toStdString(), ok ? "saved" : "incomplete");
    // Keep the newest few.
    const auto backups = SettingsBackups();
    for (size_t i = KeptSettingsBackups; i < backups.size(); ++i) {
        QDir(backups[i].first).removeRecursively();
    }
    return ok ? folder : QString{};
}

std::vector<std::pair<QString, QString>> SettingsBackups() {
    const QDir root(QDir(ConfigDirPath()).filePath(QStringLiteral("backups")));
    std::vector<std::pair<QString, QString>> backups;
    // Folder names sort by time.
    const QStringList names = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QString& name : names) {
        const QDateTime when =
            QDateTime::fromString(name, QString::fromLatin1(BackupFolderFormat));
        if (!when.isValid() || !QFile::exists(QDir(root.filePath(name)).filePath(QStringLiteral("qt-config.ini")))) {
            continue;
        }
        backups.emplace_back(root.filePath(name),
                             QLocale().toString(when, QStringLiteral("d MMM yyyy, HH:mm")));
    }
    return backups;
}

bool RestoreSettingsFiles(const QString& backup) {
    const QDir config(ConfigDirPath());
    const QDir from(backup);
    if (!from.exists(QStringLiteral("qt-config.ini"))) {
        return false;
    }
    bool ok = true;
    for (const QString name : {QStringLiteral("qt-config.ini"), QStringLiteral("frizti.ini")}) {
        if (from.exists(name)) {
            QFile::remove(config.filePath(name));
            ok &= QFile::copy(from.filePath(name), config.filePath(name));
        }
    }
    QDir(config.filePath(QStringLiteral("custom"))).removeRecursively();
    ok &= CopyDirFiles(from.filePath(QStringLiteral("custom")),
                       config.filePath(QStringLiteral("custom")));
    LOG_INFO(Frontend, "Settings restored from {}: {}", backup.toStdString(), ok ? "done" : "incomplete");
    return ok;
}

QString& PendingSettingsRestore() {
    static QString pending;
    return pending;
}

void OpenDiscord() {
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(DiscordInvite)));
}

void CopyDataFromOldFolder(QMainWindow& window) {
    namespace fs = std::filesystem;
    using namespace Common::FS;
    if (IsPortableMode()) {
        QMessageBox::information(&window, QStringLiteral("Cervin"),
                                 QObject::tr("This Cervin keeps its data in the user folder next to "
                                    "Cervin.exe."));
        return;
    }
    const bool any = std::ranges::any_of(
        std::array{LegacyEdenDir, LichiiDir, YuzuDir, SuyuDir, SudachiDir, CitronDir},
        [](EmuPath path) { return fs::is_directory(GetLegacyPath(path)); });
    if (!any) {
        QMessageBox::information(&window, QStringLiteral("Cervin"),
                                 QObject::tr("No eden or lichii folder was found in %APPDATA%."));
        return;
    }
    // The same dialog as the first launch (v5.8.2): which folder, and saves / settings / mods.
    const auto choice = UserDataMigrator::AskImport(&window, true);
    if (!choice) {
        return;
    }
    try {
        FrontendCommon::RequestProfileImport(choice->Serialize());
    } catch (const std::exception& error) {
        QMessageBox::warning(&window, QStringLiteral("Cervin"), QString::fromUtf8(error.what()));
        return;
    }
    // The copy runs when Fritchii starts, before anything reads the settings.
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    });
    window.close();
}

void OpenDonate() {
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(DonateLink)));
}

namespace {
QString OcarinaGameConfigPath() {
    return QDir(ConfigDirPath()).filePath(QStringLiteral("custom/0400486024DEC000.ini"));
}
} // namespace

QStringList OcarinaGameOverrides() {
    QFile file(OcarinaGameConfigPath());
    QStringList names;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return names;
    }
    const QString suffix = QStringLiteral("\\use_global=false");
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        // The memory layout is Fritchii's own while a Switch 2 game runs (12 GB, core.cpp), and
        // saving Game Settings during play could store it as OoT's: never the player's choice,
        // so it doesn't count (players read the banner as "my settings changed", 2026-11-11).
        if (line.endsWith(suffix) && !line.contains(QStringLiteral("memory_layout_mode"))) {
            names << line.chopped(suffix.size());
        }
    }
    return names;
}

bool ClearOcarinaGameOverrides() {
    QFile file(OcarinaGameConfigPath());
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QByteArray text = file.readAll();
    file.close();
    text.replace("\\use_global=false", "\\use_global=true");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const bool ok = file.write(text) == text.size();
    LOG_INFO(Frontend, "Ocarina of Time's game-specific settings back on the global ones: {}",
             ok ? "done" : "failed");
    return ok;
}

} // namespace FritchiiUi
