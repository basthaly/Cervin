// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/home.h"
#include "common/logging.h"

#include <algorithm>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <QApplication>
#include <QButtonGroup>
#include <QContextMenuEvent>
#include <QCursor>
#include <QQuickWidget>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QMouseEvent>
#include <QBoxLayout>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStackedLayout>
#include <QStatusBar>
#include <QStyle>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QUrl>

#include <filesystem>

#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/game_presets.h"
#include "common/string_util.h"
#include "core/core.h"
#include "core/hle/service/acc/profile_manager.h"
#include "qt_common/game_list/model.h"
#include "qt_common/qt_common.h"
#include "qt_common/config/uisettings.h"
#include "common/settings.h"
#include "qt_common/game_list/game_list_p.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/game_page.h"
#include "yuzu/fritchii/home_photos.h"
#include "yuzu/fritchii/quick_game.h"
#include <QCoreApplication>
#include "yuzu/fritchii/quick_home.h"
#include "yuzu/fritchii/quick_popup.h"
#include "yuzu/fritchii/quick_rail.h"
#include "yuzu/fritchii/quick_settings_page.h"
#include "yuzu/fritchii/multiplayer_look.h"
#include "yuzu/fritchii/quick_settings.h"
#include "yuzu/fritchii/saves_window.h"

namespace FritchiiUi {
namespace {

constexpr u64 OcarinaOfTime = 0x0400486024DEC000ULL;
constexpr int CardCover = 174;
constexpr int CardWidth = 180;
constexpr int PanelWidth = 460;

using Game = HomeGame;

QPixmap Rounded(const QPixmap& source, int size, int radius) {
    const qreal ratio = qApp->devicePixelRatio();
    QPixmap out(QSize(size, size) * ratio);
    out.setDevicePixelRatio(ratio);
    out.fill(Qt::transparent);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
        painter.setClipPath(clip);
        if (source.isNull()) {
            painter.fillRect(QRect(0, 0, size, size), QColor(0x24, 0x27, 0x2c));
        } else {
            painter.drawPixmap(QRect(0, 0, size, size), source);
        }
    }
    return out;
}

/// True for a missing or fully transparent icon (some dumps have none).
bool IsBlank(const QPixmap& pixmap) {
    if (pixmap.isNull()) {
        return true;
    }
    const QImage image = pixmap.toImage();
    const int step_x = std::max(1, image.width() / 16);
    const int step_y = std::max(1, image.height() / 16);
    for (int y = 0; y < image.height(); y += step_y) {
        for (int x = 0; x < image.width(); x += step_x) {
            if (qAlpha(image.pixel(x, y)) != 0) {
                return false;
            }
        }
    }
    return true;
}

/// A cover the player put next to the game file: "<file name>.png" or "icon.png" (the same files
/// Game Settings > Detect Icon looks at first). Read only; the game file is never changed.
QPixmap LocalCover(const QString& game_path) {
    const QFileInfo info(game_path);
    const QDir dir = info.absoluteDir();
    for (const QString& base : {info.completeBaseName(), QStringLiteral("icon")}) {
        for (const char* ext : {".png", ".jpg", ".jpeg", ".webp"}) {
            const QFileInfo candidate(dir.filePath(base + QLatin1String(ext)));
            if (!candidate.isFile() || candidate.size() > 16 * 1024 * 1024) {
                continue;
            }
            QPixmap pixmap;
            if (pixmap.load(candidate.filePath())) {
                return pixmap;
            }
        }
    }
    return {};
}

std::vector<Game> CollectGames(QStandardItemModel* model, const QPixmap& fallback) {
    std::vector<Game> games;
    std::set<QString> seen;
    if (!model) {
        return games;
    }
    const auto add = [&](const QStandardItem* item, const QStandardItem* play_time,
                         const QStandardItem* addons) {
        if (item->data(GameListItem::TypeRole).toInt() !=
            static_cast<int>(GameListItemType::Game)) {
            return;
        }
        const QString path = item->data(GameListItemPath::FullPathRole).toString();
        if (path.isEmpty() || !seen.insert(path).second) {
            return;
        }
        Game game;
        game.path = path;
        game.program_id = item->data(GameListItemPath::ProgramIdRole).toULongLong();
        game.title = item->data(GameListItemPath::TitleRole).toString();
        if (game.title.isEmpty()) {
            game.title = QFileInfo(path).completeBaseName();
        }
        const QByteArray icon_data = item->data(GameListItemPath::IconDataRole).toByteArray();
        if (!game.icon.loadFromData(icon_data)) {
            game.icon = item->data(Qt::DecorationRole).value<QPixmap>();
        }
        if (IsBlank(game.icon)) {
            game.icon = LocalCover(path);
        }
        if (IsBlank(game.icon)) {
            // No icon in the dump and none next to it: Fritchii's own icon, not an empty square.
            game.icon = fallback;
            game.own_icon = false;
        }
        if (play_time != nullptr) {
            game.play_time = play_time->data(GameListItemPlayTime::PlayTimeRole).toULongLong();
        }
        if (addons != nullptr) {
            game.addons = addons->data(Qt::DisplayRole).toString();
        }
        games.push_back(std::move(game));
    };
    for (int row = 0; row < model->rowCount(); ++row) {
        const QStandardItem* top = model->item(row);
        if (!top) {
            continue;
        }
        if (top->hasChildren()) {
            for (int child = 0; child < top->rowCount(); ++child) {
                add(top->child(child), top->child(child, GameListModel::COLUMN_PLAY_TIME),
                    top->child(child, GameListModel::COLUMN_ADD_ONS));
            }
        } else {
            add(top, model->item(row, GameListModel::COLUMN_PLAY_TIME),
                model->item(row, GameListModel::COLUMN_ADD_ONS));
        }
    }
    return games;
}

/// "Pokopia (v2.0.1a) (DUMP)": the name, and what its brackets say ("v2.0.1a, DUMP"): on a cover
/// both dumps read "Pokopia (v2.0.1a) (DU...".
std::pair<QString, QString> SplitTitle(const QString& title) {
    static const QRegularExpression pattern(
        QStringLiteral("^(.*?\\S)((?:\\s*[\\(\\[][^\\)\\]]*[\\)\\]])+)\\s*$"));
    const QRegularExpressionMatch match = pattern.match(title);
    if (!match.hasMatch()) {
        return {title, {}};
    }
    static const QRegularExpression inside(QStringLiteral("[\\(\\[]([^\\)\\]]*)[\\)\\]]"));
    QStringList tags;
    for (auto it = inside.globalMatch(match.captured(2)); it.hasNext();) {
        const QString tag = it.next().captured(1).trimmed();
        if (!tag.isEmpty()) {
            tags.append(tag);
        }
    }
    return {match.captured(1), tags.join(QStringLiteral(", "))};
}

/// The middle square of a photo.
QPixmap SquarePhoto(const QString& file) {
    QImage image(file);
    const int side = std::min(image.width(), image.height());
    image = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side);
    return QPixmap::fromImage(side > 512 ? image.scaled(512, 512, Qt::IgnoreAspectRatio,
                                                        Qt::SmoothTransformation)
                                         : image);
}

/// The games started in Cervin, newest first: "<program id> <unix time>" lines in
/// config/cervin-recent.txt (Cervin 2026-11-29, for the home screen's "Continue").
std::filesystem::path RecentFile() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "cervin-recent.txt";
}

std::vector<std::pair<u64, qint64>> ReadRecent() {
    std::vector<std::pair<u64, qint64>> recent;
    QFile file(QString::fromStdString(Common::FS::PathToUTF8String(RecentFile())));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return recent;
    }
    while (!file.atEnd()) {
        const QList<QByteArray> parts = file.readLine().trimmed().split(' ');
        bool id_ok = false;
        bool time_ok = false;
        if (parts.size() == 2) {
            const u64 id = parts[0].toULongLong(&id_ok, 16);
            const qint64 when = parts[1].toLongLong(&time_ok);
            if (id_ok && time_ok && id != 0) {
                recent.emplace_back(id, when);
            }
        }
    }
    return recent;
}

void WriteRecent(u64 program_id) {
    const std::vector<std::pair<u64, qint64>> old = ReadRecent();
    QStringList lines;
    lines.append(QStringLiteral("%1 %2")
                     .arg(QString::number(program_id, 16))
                     .arg(QDateTime::currentSecsSinceEpoch()));
    for (const std::pair<u64, qint64>& entry : old) {
        if (entry.first != program_id && lines.size() < 30) {
            lines.append(QStringLiteral("%1 %2")
                             .arg(QString::number(entry.first, 16))
                             .arg(entry.second));
        }
    }
    QFile file(QString::fromStdString(Common::FS::PathToUTF8String(RecentFile())));
    if (file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        lines.append(QString{});
        const QByteArray text = lines.join(QChar(10)) /* one per line */.toUtf8();
        file.write(text);
    }
}

/// A library card: the cover, the name and the play time. A click selects the game, a double
/// click plays it, a right click opens the game list's menu for it.
class GameCard final : public QFrame {
public:
    using QFrame::QFrame;
    std::function<void()> on_click;
    std::function<void()> on_double_click;
    std::function<void(const QPoint&)> on_menu;

protected:
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) &&
            on_click) {
            on_click();
        }
        QFrame::mouseReleaseEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && on_double_click) {
            on_double_click();
        }
    }
    void contextMenuEvent(QContextMenuEvent* event) override {
        if (on_menu) {
            on_menu(event->globalPos());
        }
    }
};

QString ProfileName() {
    if (QtCommon::system == nullptr) {
        return {};
    }
    auto& manager = QtCommon::system->GetProfileManager();
    const auto user = manager.GetUser(Settings::values.current_user.GetValue());
    Service::Account::ProfileBase profile{};
    if (!user.has_value() || !manager.GetProfileBase(*user, profile)) {
        return {};
    }
    return QString::fromStdString(Common::StringFromFixedZeroTerminatedBuffer(
        reinterpret_cast<const char*>(profile.username.data()), profile.username.size()));
}

} // namespace

Home::Home(QMainWindow* window_, QBoxLayout* central, QWidget* game_list_, QWidget* placeholder_,
           HomeHooks hooks_)
    : QObject(window_), window{window_}, game_list{game_list_}, placeholder{placeholder_},
      hooks{std::move(hooks_)} {
    // Cervin: the Saves window's copy list shows each game's name and icon from the game list.
    SetSaveGameInfoLookup([model = hooks.model](u64 program_id) -> std::optional<SaveGameInfo> {
        for (const auto& game : CollectGames(model, QPixmap{})) {
            if (game.program_id == program_id) {
                return SaveGameInfo{game.title, game.icon};
            }
        }
        return std::nullopt;
    });

    // The classic menus live behind the rail's menu button. A zero-height bar keeps every
    // shortcut working and stays out of the way when fullscreen shows the bar again.
    window->menuBar()->setFixedHeight(0);

    // CERVIN_TEST_PHOTOS_DIR=<folder>: another folder than the player's.
    const QString test_photos = qEnvironmentVariable("CERVIN_TEST_PHOTOS_DIR");
    photos = std::make_unique<HomePhotos>(
        test_photos.isEmpty()
            ? Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir) / "photos"
            : std::filesystem::path{test_photos.toStdU16String()});
    rail = MakeRail();
    page = MakePage();
    if (top_bar) {
        central->setDirection(QBoxLayout::TopToBottom);
        central->setSpacing(0);
        connect(library_button, &QToolButton::toggled, this, &Home::SyncTopBar);
    }
    central->insertWidget(0, rail);
    central->addWidget(page, 1);

    game_list->installEventFilter(this);
    placeholder->installEventFilter(this);

    refresh_timer = new QTimer(this);
    refresh_timer->setSingleShot(true);
    refresh_timer->setInterval(150);
    connect(refresh_timer, &QTimer::timeout, this, &Home::Refresh);
    layout_timer = new QTimer(this);
    layout_timer->setSingleShot(true);
    layout_timer->setInterval(120);
    connect(layout_timer, &QTimer::timeout, this, &Home::RebuildGrid);
    if (hooks.model) {
        const auto later = [this] { refresh_timer->start(); };
        connect(hooks.model, &QAbstractItemModel::rowsInserted, this, later);
        connect(hooks.model, &QAbstractItemModel::rowsRemoved, this, later);
        connect(hooks.model, &QAbstractItemModel::modelReset, this, later);
        connect(hooks.model, &QAbstractItemModel::dataChanged, this, later);
    }
    QTimer::singleShot(0, this, &Home::Restore);
}

Home::~Home() = default;

QToolButton* Home::RailButton(const QString& icon, const QString& tip) {
    auto* button = new QToolButton(rail);
    button->setObjectName(QStringLiteral("FritchiiRailButton"));
    button->setIcon(Icon(icon, 22));
    button->setIconSize(QSize(22, 22));
    button->setToolTip(tip);
    // The Qt Quick rail's icon (Theme.icons).
    button->setProperty("cervinIcon",
                        icon == QStringLiteral("network") ? QStringLiteral("globe") : icon);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QWidget* Home::MakeRail() {
    rail = new QWidget;
    rail->setObjectName(QStringLiteral("FritchiiRail"));
    rail->setAttribute(Qt::WA_StyledBackground);
    rail->setFixedWidth(76); // Cervin 2026-11-30: the Qt Quick mockup's rail
    auto* layout = new QVBoxLayout(rail);
    layout->setContentsMargins(14, 18, 14, 18);
    layout->setSpacing(8);

    library_button = RailButton(QStringLiteral("home"), tr("Home"));
    library_button->setCheckable(true);
    library_button->setProperty("cervinRailItem", QStringLiteral("library"));
    connect(library_button, &QToolButton::clicked, this, &Home::ShowHome);

    settings_button = RailButton(QStringLiteral("sliders"), tr("Settings"));
    settings_button->setProperty("cervinRailItem", QStringLiteral("settings"));
    connect(settings_button, &QToolButton::clicked, this, [this] {
        OpenSettingsPage();
        SyncRail();
    });

    // Cervin: the multiplayer rooms one click away; they open as pages (FritchiiUi::ShowAsPage).
    QToolButton* network = RailButton(QStringLiteral("network"), tr("Multiplayer"));
    network->setProperty("cervinRailItem", QStringLiteral("network"));
    connect(network, &QToolButton::clicked, this, [network] { OpenMultiplayer(network); });

    // Cervin (owner 2026-11-30): the classic menus open as a Qt Quick panel (QuickMenuPopup over
    // the same menus; the drop-down menu stays if it can't load). Help is one of them: no button
    // of its own any more.
    auto* classic = new QMenu(window);
    for (QMenu* menu : hooks.classic_menus) {
        classic->addMenu(menu);
    }
    auto* classic_popup = new QuickMenuPopup(window, hooks.classic_menus);
    classic_popup->setObjectName(QStringLiteral("CervinMenuPopup"));
    QToolButton* menu_button = RailButton(QStringLiteral("menu"), tr("Menu"));
    menu_button->setProperty("cervinRailBottom", true);
    connect(menu_button, &QToolButton::clicked, this, [this, classic, classic_popup, menu_button] {
        // The bar on top: under its right end.
        if (top_bar && classic_popup->PopupAt(window->centralWidget()->mapToGlobal(QPoint(
                           window->centralWidget()->width() - 660 - 18, rail->height())))) {
            return;
        }
        if (classic_popup->Popup(menu_button->isVisible() ? menu_button : rail, true)) {
            return;
        }
        const QSize size = classic->sizeHint();
        classic->exec(menu_button->mapToGlobal(
            QPoint(menu_button->width() + 8, menu_button->height() - size.height())));
    });

    // Discord and Donate are on the home page itself (MakePage), with their names.
    // Cervin (2026-11-29, the mockup's order): Home, Multiplayer, Settings; the menus at the bottom.
    if (!hooks.network_menu) {
        network->setProperty("cervinRailHidden", true);
    }
    // Cervin (owner 2026-11-30): the rail in Qt Quick (QuickRailBridge); the buttons stay,
    // hidden, as its source, and show themselves if the view can't load.
    if (!qEnvironmentVariableIsSet("CERVIN_WIDGET_HOME")) {
        rail_bridge =
            new QuickRailBridge(rail, {library_button, network, settings_button, menu_button});
        if (QQuickWidget* const view = rail_bridge->MakeView(rail)) {
            // Owner 2026-12-27: a bar on top, with names, in place of the column of icons.
            top_bar = true;
            rail->setProperty("cervinTopBar", true);
            rail->setMinimumWidth(0);
            rail->setMaximumWidth(QWIDGETSIZE_MAX);
            rail->setFixedHeight(68);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->addWidget(view);
            for (QToolButton* const button : {library_button, network, settings_button, menu_button}) {
                button->hide();
            }
            return rail;
        }
    }
    layout->addWidget(library_button);
    if (hooks.network_menu) {
        layout->addWidget(network);
    } else {
        network->hide();
    }
    layout->addWidget(settings_button);
    layout->addStretch(1);
    layout->addWidget(menu_button);
    return rail;
}

QWidget* Home::MakePage() {
    // Cervin (owner 2026-11-29, after the "Nouvelle interface" mockup): a greeting and the search
    // on top, the game to continue in a large card with its Play button and quick settings, then
    // the library as covers with tabs.
    page = new QWidget;
    page->setObjectName(QStringLiteral("CervinPages"));
    page_stack = new QStackedLayout(page);
    connect(page_stack, &QStackedLayout::currentChanged, this, [this] {
        SyncRail();
        SyncTopBar();
        // Cervin: a player's controls page left for another page closes (unsaved), so its
        // controller does not stay in configuration mode behind the library or a game.
        if (settings_sub != nullptr && page_stack->currentWidget() != settings_sub) {
            QTimer::singleShot(0, this, [this] {
                if (settings_sub != nullptr && page_stack->currentWidget() != settings_sub) {
                    CloseSettingsSubPage();
                }
            });
        }
    });
    page_stack->setContentsMargins(0, 0, 0, 0);
    // Cervin (owner 2026-11-30): the home screen in Qt Quick (qml/HomeView.qml); the widget one
    // below stays for CERVIN_WIDGET_HOME=1 and in case the view can't load.
    if (!qEnvironmentVariableIsSet("CERVIN_WIDGET_HOME")) {
        quick = new QuickHomeBridge(
            this, {
                      .play =
                          [this](const QString& path) {
                              for (const Game& game : games) {
                                  if (game.path == path) {
                                      hooks.play(game.path, game.program_id);
                                      return;
                                  }
                              }
                          },
                      .select =
                          [this](const QString& path) {
                              for (const Game& game : games) {
                                  if (game.path == path) {
                                      hero_picked = true;
                                      SetHeroGame(&game);
                                      PushHero();
                                      return;
                                  }
                              }
                          },
                      .open_game = [this](const QString& path) { OpenGame(path); },
                      .show_menu = [this](const QString& path) { GameMenu(path, QCursor::pos()); },
                      .add_games = [this] { hooks.add_folder(); },
                      .show_list = [this] { ShowList(); },
                      .set_choice =
                          [this](int choice, int index) {
                              const std::vector<QuickChoice> list = GameQuickChoices();
                              if (choice < 0 || choice >= static_cast<int>(list.size()) ||
                                  hero_id == 0 || !hooks.with_game_settings ||
                                  hooks.emulation_running()) {
                                  return;
                              }
                              const QuickChoice& item = list[static_cast<size_t>(choice)];
                              const std::optional<u32> value =
                                  index <= 0 || index > static_cast<int>(item.items.size())
                                      ? std::nullopt
                                      : std::optional<u32>{
                                            item.items[static_cast<size_t>(index - 1)].second};
                              hooks.with_game_settings(hero_id, [&] {
                                  item.write(value);
                                  return true;
                              });
                              PushHero();
                          },
                      .pick_photos =
                          [this](const QString& kind) {
                              // The whole album at once, but one cover or background.
                              const QString filter =
                                  tr("Pictures") +
                                  QStringLiteral(" (*.jpg *.jpeg *.png *.webp *.bmp *.gif *.avif "
                                                 "*.heic)");
                              const QString path = hero_path;
                              const QString folder = QStandardPaths::writableLocation(
                                  QStandardPaths::PicturesLocation);
                              const QStringList files =
                                  kind == QStringLiteral("album")
                                      ? QFileDialog::getOpenFileNames(window, tr("Add photos"),
                                                                      folder, filter)
                                      : QStringList{QFileDialog::getOpenFileName(
                                            window, tr("Choose a photo"), folder, filter)};
                              if (!files.isEmpty() && !files.first().isEmpty()) {
                                  AddPhotos(path, kind, files);
                              }
                          },
                      .add_photos = [this](const QString& path, const QString& kind,
                                           const QStringList& files) {
                          AddPhotos(path, kind, files);
                      },
                      .use_photo =
                          [this](const QString& photo, const QString& kind) {
                              const QString key = HomePhotos::Key(hero_id, hero_path);
                              if (kind == QStringLiteral("cover")) {
                                  photos->SetCover(key, photo);
                              } else {
                                  photos->SetBackground(key, photo);
                              }
                              Refresh();
                          },
                      .remove_photo =
                          [this](const QString& photo) {
                              photos->Remove(HomePhotos::Key(hero_id, hero_path), photo);
                              Refresh();
                          },
                      .set_position =
                          [this](int position) {
                              photos->SetPosition(HomePhotos::Key(hero_id, hero_path), position);
                              PushHero();
                          },
                      .set_common =
                          [this](bool on) {
                              const QString key = HomePhotos::Key(hero_id, hero_path);
                              if (on) {
                                  HomePhotos::Background background =
                                      photos->Get(key).background;
                                  if (background.photo.isEmpty()) {
                                      background = {QStringLiteral("peak:%1").arg(palettes[key]),
                                                    12};
                                  }
                                  photos->SetCommon(background);
                              } else {
                                  photos->SetCommon(std::nullopt);
                              }
                              PushHero();
                          },
                      .set_list = [this](bool list) { photos->SetList(list); },
                  });
        if (QQuickWidget* const view = quick->MakeView(page, rail_bridge)) {
            quick->SetListShown(photos->List());
            home_view = view;
            page_stack->addWidget(home_view);
            HomeHooks game_hooks = hooks;
            // The game page's "Settings" card: the global settings (owner 2026-12-06: the game's
            // own values are set on its page now).
            game_hooks.open_game_settings_page = [this](u64 program_id) {
                if (quick_settings != nullptr) {
                    ShowSettingsView();
                } else {
                    for (const Game& game : games) {
                        if (game.program_id == program_id) {
                            hooks.game_settings(program_id, game.path.toStdString());
                        }
                    }
                }
            };
            quick_game = new QuickGameBridge(this, window, game_hooks, [this] { ShowHomeView(); });
            if (QQuickWidget* const game = quick_game->MakeView(page)) {
                game_view = game;
                page_stack->addWidget(game_view);
            } else {
                delete quick_game;
                quick_game = nullptr;
            }
            quick_settings = new QuickSettingsBridge(
                this, {
                          .save = hooks.save_settings,
                          .emulation_running = hooks.emulation_running,
                          .with_game_settings = hooks.with_game_settings,
                          // Over a game, a classic window opens once Settings stepped aside
                          // (they would hide it).
                          .open_classic =
                              [this] {
                                  CloseSettingsOverlay();
                                  hooks.open_settings();
                              },
                          .back =
                              [this] {
                                  if (SettingsOverlayShown()) {
                                      CloseSettingsOverlay();
                                  } else {
                                      ShowHomeView();
                                  }
                              },
                          .add_folder = hooks.add_folder,
                          .games_changed = hooks.games_changed,
                          .open_controls =
                              [this](int player) {
                                  if (!hooks.controls_page) {
                                      CloseSettingsOverlay();
                                      hooks.open_controls(player);
                                      return;
                                  }
                                  // Over a game: the same page, in the window Settings are in
                                  // (it was the classic window; owner 2026-12-27).
                                  if (SettingsOverlayShown()) {
                                      ShowOverlaySubPage(hooks.controls_page(
                                          player, [this] { CloseOverlaySubPage(true); }));
                                      return;
                                  }
                                  if (QWidget* const sub = hooks.controls_page(
                                          player, [this] { CloseSettingsSubPage(); })) {
                                      ShowSettingsSubPage(sub);
                                  }
                              },
                          .hotkeys_changed = hooks.hotkeys_changed,
                          .language_changed = hooks.language_changed,
                          // A game's settings don't change while a game runs.
                          .open_game_page =
                              [this](u64 program_id) {
                                  if (!SettingsOverlayShown()) {
                                      ShowSettingsView(program_id);
                                  }
                              },
                          .hotkeys = hooks.hotkeys,
                      });
            if (QQuickWidget* const view_settings = quick_settings->MakeView(page)) {
                settings_view = view_settings;
                page_stack->addWidget(settings_view);
                if (quick_game != nullptr) {
                    quick_game->SetOptionSource({
                        .read = [this](u64 program_id) {
                            return quick_settings->GameOptions(program_id);
                        },
                        .write = [this](u64 program_id, int row, const QVariant& value) {
                            quick_settings->SetGameOption(program_id, row, value);
                        },
                        .page_game = [this](u64 program_id) {
                            quick_settings->SetPageGame(program_id);
                        },
                        .settings = quick_settings,
                    });
                }
            } else {
                delete quick_settings;
                quick_settings = nullptr;
            }
            game_page = new GamePage(window, hooks, [this] { ShowHomeView(); });
            page_stack->addWidget(game_page);
            return page;
        }
        delete quick;
        quick = nullptr;
    }
    home_view = new QWidget(page);
    home_view->setObjectName(QStringLiteral("FritchiiHome"));
    home_view->setAttribute(Qt::WA_StyledBackground);
    page_stack->addWidget(home_view);
    game_page = new GamePage(window, hooks, [this] { ShowHomeView(); });
    page_stack->addWidget(game_page);

    auto* layout = new QVBoxLayout(home_view);
    layout->setContentsMargins(36, 26, 36, 0);
    layout->setSpacing(22);

    auto* header = new QHBoxLayout;
    header->setSpacing(10);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(4);
    greeting = new QLabel(home_view);
    greeting->setObjectName(QStringLiteral("CervinHomeGreeting"));
    summary = new QLabel(home_view);
    summary->setObjectName(QStringLiteral("CervinHomeSummary"));
    titles->addWidget(greeting);
    titles->addWidget(summary);
    header->addLayout(titles, 1);

    search = new QLineEdit(home_view);
    search->setObjectName(QStringLiteral("CervinHomeSearch"));
    search->setPlaceholderText(tr("Search a game"));
    search->setClearButtonEnabled(true);
    search->addAction(Icon(QStringLiteral("search"), 16), QLineEdit::LeadingPosition);
    search->setFixedWidth(280);
    search->setFocusPolicy(Qt::ClickFocus);
    connect(search, &QLineEdit::textChanged, this, [this] { RebuildGrid(); });
    header->addWidget(search);

    // v5.8.3: the Saves window (export, import, copy between Fritchii, Eden and Lichii).
    auto* saves = new QPushButton(Icon(QStringLiteral("list"), 17), tr("Saves"), home_view);
    saves->setObjectName(QStringLiteral("CervinHomeButton"));
    saves->setCursor(Qt::PointingHandCursor);
    saves->setFocusPolicy(Qt::NoFocus);
    connect(saves, &QPushButton::clicked, this,
            [this] { ShowSavesWindow(window, hooks.emulation_running); });
    header->addWidget(saves);
    auto* add = new QPushButton(Icon(QStringLiteral("plus"), 17), tr("Add games"), home_view);
    add->setObjectName(QStringLiteral("CervinHomeButton"));
    add->setCursor(Qt::PointingHandCursor);
    add->setFocusPolicy(Qt::NoFocus);
    connect(add, &QPushButton::clicked, this, [this] { hooks.add_folder(); });
    header->addWidget(add);
    layout->addLayout(header);

    scroll = new QScrollArea(home_view);
    scroll->setObjectName(QStringLiteral("CervinHomeScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The number of columns follows the width (eventFilter).
    scroll->viewport()->installEventFilter(this);
    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("CervinHomeContent"));
    auto* column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 0, 36);
    column->setSpacing(28);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    // The game to continue (the last one played, or the card the player clicked).
    hero = new QFrame(content);
    hero->setObjectName(QStringLiteral("CervinHero"));
    hero->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(hero, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (hero_path.isEmpty()) {
            return;
        }
        QMenu menu;
        if (hooks.game_menu) {
            hooks.game_menu(menu, hero_id, hero_path.toStdString());
        }
        menu.addSeparator();
        menu.addAction(tr("Delete Shader Cache..."), &menu,
                       [this] { hooks.delete_shader_cache(hero_id); });
        menu.exec(hero->mapToGlobal(pos));
    });
    auto* hero_row = new QHBoxLayout(hero);
    hero_row->setContentsMargins(24, 24, 24, 24);
    hero_row->setSpacing(28);
    hero_cover = new QLabel(hero);
    hero_cover->setFixedSize(200, 200);
    hero_row->addWidget(hero_cover, 0, Qt::AlignTop);

    auto* info = new QVBoxLayout;
    info->setSpacing(10);
    info->addStretch(1);
    hero_kicker = new QLabel(hero);
    hero_kicker->setObjectName(QStringLiteral("CervinHeroKicker"));
    hero_name = new QLabel(hero);
    hero_name->setObjectName(QStringLiteral("CervinHeroName"));
    hero_name->setWordWrap(true);
    hero_meta = new QLabel(hero);
    hero_meta->setObjectName(QStringLiteral("CervinHeroMeta"));
    hero_meta->setWordWrap(true);
    info->addWidget(hero_kicker);
    info->addWidget(hero_name);
    info->addWidget(hero_meta);
    info->addSpacing(6);
    auto* actions = new QHBoxLayout;
    actions->setSpacing(10);
    auto* play = new QPushButton(Glyph(QStringLiteral("play"), 0x16121f, 18), tr("Play"), hero);
    play->setObjectName(QStringLiteral("CervinHeroPlay"));
    play->setIconSize(QSize(18, 18));
    play->setCursor(Qt::PointingHandCursor);
    connect(play, &QPushButton::clicked, this, [this] {
        if (!hero_path.isEmpty()) {
            hooks.play(hero_path, hero_id);
        }
    });
    auto* all = new QPushButton(tr("Game page"), hero);
    all->setObjectName(QStringLiteral("CervinHeroSecondary"));
    all->setCursor(Qt::PointingHandCursor);
    connect(all, &QPushButton::clicked, this, [this] {
        if (!hero_path.isEmpty()) {
            OpenGame(hero_path);
        }
    });
    actions->addWidget(play);
    actions->addWidget(all);
    actions->addStretch(1);
    info->addLayout(actions);
    info->addStretch(1);
    hero_row->addLayout(info, 1);

    panel = new QFrame(hero);
    panel->setObjectName(QStringLiteral("CervinQuickPanel"));
    panel->setFixedWidth(PanelWidth);
    panel_layout = new QVBoxLayout(panel);
    panel_layout->setContentsMargins(0, 0, 0, 0);
    panel_layout->setSpacing(8);
    hero_row->addWidget(panel, 0, Qt::AlignVCenter);
    column->addWidget(hero);

    // The library: tabs, then the covers.
    auto* library_row = new QHBoxLayout;
    library_row->setSpacing(6);
    auto* heading = new QLabel(tr("Library"), content);
    heading->setObjectName(QStringLiteral("CervinSectionTitle"));
    library_row->addWidget(heading);
    library_row->addSpacing(12);
    auto* tabs = new QButtonGroup(content);
    tabs->setExclusive(true);
    const QStringList tab_names{tr("All"), tr("Played"), tr("Favorites")};
    for (int i = 0; i < tab_names.size(); ++i) {
        auto* button = new QPushButton(tab_names[i], content);
        button->setObjectName(QStringLiteral("CervinTab"));
        button->setCheckable(true);
        button->setChecked(i == tab);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        tabs->addButton(button, i);
        library_row->addWidget(button);
    }
    connect(tabs, &QButtonGroup::idClicked, this, [this](int id) {
        tab = id;
        RebuildGrid();
    });
    library_row->addStretch(1);
    auto* list = new QPushButton(Icon(QStringLiteral("list"), 16), tr("Detailed list"), content);
    list->setObjectName(QStringLiteral("CervinLink"));
    list->setCursor(Qt::PointingHandCursor);
    list->setFocusPolicy(Qt::NoFocus);
    connect(list, &QPushButton::clicked, this, &Home::ShowList);
    library_row->addWidget(list);
    column->addLayout(library_row);

    grid_box = new QWidget(content);
    grid_box->setObjectName(QStringLiteral("CervinLibraryGrid"));
    grid = new QGridLayout(grid_box);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(20);
    grid->setVerticalSpacing(24);
    grid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    column->addWidget(grid_box);
    empty_note = new QLabel(content);
    empty_note->setObjectName(QStringLiteral("CervinEmptyNote"));
    empty_note->setWordWrap(true);
    empty_note->hide();
    column->addWidget(empty_note);
    column->addStretch(1);
    return page;
}

QString Home::PlayTimeText(u64 seconds) {
    if (seconds == 0) {
        return tr("Never played");
    }
    const u64 hours = seconds / 3600;
    const u64 minutes = (seconds % 3600) / 60;
    if (hours == 0) {
        return tr("%1 min").arg((std::max)(u64{1}, minutes));
    }
    return tr("%1 h %2").arg(hours).arg(minutes, 2, 10, QLatin1Char('0'));
}

QString Home::AgoText(qint64 seconds) {
    if (seconds < 3600) {
        return tr("%1 min ago").arg((std::max)(qint64{1}, seconds / 60));
    }
    if (seconds < 24 * 3600) {
        return tr("%1 h ago").arg(seconds / 3600);
    }
    if (seconds < 48 * 3600) {
        return tr("yesterday");
    }
    return tr("%1 days ago").arg(seconds / (24 * 3600));
}

void Home::Refresh() {
    games = CollectGames(hooks.model, window->windowIcon().pixmap(256));

    const QString name = ProfileName();
    const int hour = QTime::currentTime().hour();
    const bool evening = hour >= 18 || hour < 5;
    const QString greeting_text =
        name.isEmpty() ? (evening ? tr("Good evening") : tr("Hello"))
                       : (evening ? tr("Good evening, %1") : tr("Hello, %1")).arg(name);
    u64 total = 0;
    for (const Game& game : games) {
        total += game.play_time;
    }
    const QString summary_text =
        games.empty() ? tr("Add a folder of games to start.")
                      : tr("%n game(s)", "", static_cast<int>(games.size())) +
                            QStringLiteral(" · ") + tr("%1 played in all").arg(PlayTimeText(total));
    ApplyPhotos();
    if (quick == nullptr) {
        greeting->setText(greeting_text);
        summary->setText(summary_text);
    }

    // The game to continue: the card picked, else the last game started, else the most played,
    // else Ocarina of Time, else the first.
    const auto find = [this](const auto& match) -> const Game* {
        for (const Game& game : games) {
            if (match(game)) {
                return &game;
            }
        }
        return nullptr;
    };
    const Game* pick = nullptr;
    if (hero_picked && !hero_path.isEmpty()) {
        pick = find([this](const Game& game) { return game.path == hero_path; });
    }
    if (pick == nullptr) {
        hero_picked = false;
        for (const auto& [id, when] : ReadRecent()) {
            pick = find([id](const Game& game) { return game.program_id == id; });
            if (pick != nullptr) {
                break;
            }
        }
    }
    if (pick == nullptr) {
        const auto most = std::max_element(games.begin(), games.end(),
                                           [](const Game& a, const Game& b) {
                                               return a.play_time < b.play_time;
                                           });
        if (most != games.end() && most->play_time > 0) {
            pick = &*most;
        }
    }
    if (pick == nullptr) {
        pick = find([](const Game& game) { return game.program_id == OcarinaOfTime; });
    }
    if (pick == nullptr && !games.empty()) {
        pick = &games.front();
    }
    SetHeroGame(pick);
    if (quick != nullptr) {
        PushQuick(summary_text);
        return;
    }
    UpdateHero();
    RebuildGrid();
}

void Home::SetHeroGame(const HomeGame* game) {
    hero_path = game ? game->path : QString{};
    hero_title = game ? game->title : QString{};
    hero_id = game ? game->program_id : 0;
}

void Home::ApplyPhotos() {
    std::set<QString> keys;
    for (const Game& game : games) {
        keys.insert(HomePhotos::Key(game.program_id, game.path));
    }
    photos->SetKnown(keys);
    // A landscape per game: the same one each time, and not the same for two games while there
    // are enough of them (the keys come in order).
    palettes.clear();
    std::set<int> taken;
    const auto pick = [&](const QString& key, int first) {
        int palette = first;
        for (int step = 0; step < PeakPalettes && taken.contains(palette); ++step) {
            palette = (palette + 1) % PeakPalettes;
        }
        taken.insert(palette);
        if (taken.size() == static_cast<size_t>(PeakPalettes)) {
            taken.clear();
        }
        palettes[key] = palette;
    };
    for (const Game& game : games) {
        if (game.program_id == Settings::MarioKartWorldProgramId) {
            pick(HomePhotos::Key(game.program_id, game.path), 0);
        } else if (game.program_id == OcarinaOfTime) {
            pick(HomePhotos::Key(game.program_id, game.path), 1);
        }
    }
    for (const QString& key : keys) {
        if (!palettes.contains(key)) {
            bool ok = false;
            const uint hash = key.right(8).toUInt(&ok, 16);
            pick(key, static_cast<int>(hash % PeakPalettes));
        }
    }
    for (Game& game : games) {
        const QString key = HomePhotos::Key(game.program_id, game.path);
        const QString cover = photos->Get(key).cover;
        if (!cover.isEmpty()) {
            auto& [photo, square] = photo_covers[key];
            if (photo != cover) {
                photo = cover;
                square = SquarePhoto(photos->File(cover));
            }
            if (!square.isNull()) {
                game.icon = square;
                game.own_icon = true;
                continue;
            }
        }
        if (!game.own_icon) {
            static std::map<int, QPixmap> drawn;
            QPixmap& peak = drawn[palettes[key]];
            if (peak.isNull()) {
                peak = PeakCover(palettes[key], 512);
            }
            if (!peak.isNull()) {
                game.icon = peak;
            }
        }
    }
}

void Home::AddPhotos(const QString& path, const QString& kind, const QStringList& files) {
    const auto game =
        std::ranges::find_if(games, [&path](const Game& entry) { return entry.path == path; });
    if (game == games.end()) {
        return;
    }
    const QString key = HomePhotos::Key(game->program_id, game->path);
    int added = 0;
    for (const QString& file : files) {
        const QString photo = file.isEmpty() ? QString{} : photos->Add(key, file);
        if (photo.isEmpty()) {
            continue;
        }
        if (added++ == 0 && kind == QStringLiteral("cover")) {
            photos->SetCover(key, photo);
        } else if (added == 1 && kind == QStringLiteral("background")) {
            photos->SetBackground(key, photo);
        }
    }
    LOG_INFO(Frontend, "Home: {} of {} photos added ({})", added, files.size(),
             kind.toStdString());
    Refresh();
    quick->Notice(added == 0                             ? tr("This file is not a picture Cervin can read.")
                  : kind == QStringLiteral("cover")      ? tr("Cover changed")
                  : kind == QStringLiteral("background") ? tr("Background changed")
                                                         : tr("%n photo(s) added", "", added));
}

void Home::PushQuick(const QString& summary_text) {
    QVariantList list;
    for (const Game& game : games) {
        const QString key = HomePhotos::Key(game.program_id, game.path);
        const auto [name, tags] = SplitTitle(game.title);
        QVariantMap entry;
        entry[QStringLiteral("title")] = name;
        entry[QStringLiteral("tags")] = tags;
        // Written on a drawn cover: "Ocarina of Time" rather than its series.
        entry[QStringLiteral("art")] =
            game.own_icon ? QString{} : name.section(QStringLiteral(": "), -1);
        entry[QStringLiteral("path")] = game.path;
        entry[QStringLiteral("time")] = PlayTimeText(game.play_time);
        entry[QStringLiteral("seconds")] = static_cast<double>(game.play_time);
        entry[QStringLiteral("favorite")] =
            UISettings::values.favorited_ids.contains(game.program_id);
        entry[QStringLiteral("cover")] = quick->AddCover(key, Rounded(game.icon, 428, 32));
        list.append(entry);
    }
    quick->SetGames(summary_text, list);
    PushHero();
}

void Home::PushHero() {
    QVariantMap hero_map;
    QVariantList hero_choices;
    const bool running = hooks.emulation_running();
    for (const Game& game : games) {
        if (game.path != hero_path) {
            continue;
        }
        const QString key = HomePhotos::Key(game.program_id, game.path);
        const auto [name, tags] = SplitTitle(game.title);
        hero_map[QStringLiteral("title")] = name;
        hero_map[QStringLiteral("path")] = game.path;
        hero_map[QStringLiteral("meta")] =
            tags.isEmpty() ? GameMeta(game) : tags + QStringLiteral(" · ") + GameMeta(game);
        hero_map[QStringLiteral("cover")] = quick->AddCover(key, Rounded(game.icon, 428, 32));

        const HomePhotos::Game own = photos->Get(key);
        const HomePhotos::Background background = photos->Common().value_or(own.background);
        const QString file = photos->File(background.photo);
        const bool drawn = file.isEmpty();
        const int palette = background.photo.startsWith(QStringLiteral("peak:"))
                                ? background.photo.mid(5).toInt()
                                : palettes[key];
        hero_map[QStringLiteral("background")] =
            drawn ? QStringLiteral("image://cervin/peak/%1").arg(palette)
                  : QUrl::fromLocalFile(file).toString();
        // The drawn mountain keeps its top in view.
        hero_map[QStringLiteral("position")] = drawn ? 12 : background.position;
        hero_map[QStringLiteral("photo")] = !drawn;
        hero_map[QStringLiteral("ownCover")] = !own.cover.isEmpty();
        hero_map[QStringLiteral("common")] = photos->Common().has_value();
        QVariantList album;
        for (const QString& photo : own.album) {
            album.append(QVariantMap{
                {QStringLiteral("name"), photo},
                {QStringLiteral("url"), QUrl::fromLocalFile(photos->File(photo)).toString()}});
        }
        hero_map[QStringLiteral("album")] = album;
        break;
    }
    // The hero game's console mode and DLSS priority (as on the game page), and its button's
    // label: the values it plays with, its own or the main settings'.
    QStringList label;
    if (hero_id != 0) {
        std::vector<QuickChoice> choices = GameQuickChoices();
        std::vector<std::optional<u32>> own(choices.size());
        if (hooks.with_game_settings && !running) {
            hooks.with_game_settings(hero_id, [&] {
                for (size_t i = 0; i < choices.size(); ++i) {
                    own[i] = choices[i].read();
                }
                return false;
            });
        }
        const auto shown = [&](size_t i, u32 global) {
            const u32 value = own[i] ? *own[i] : global;
            for (const auto& [text, item] : choices[i].items) {
                if (item == value) {
                    return text.section(QStringLiteral(" ("), 0, 0);
                }
            }
            return QString{};
        };
        for (const size_t i : {size_t{2}, size_t{0}}) {
            QStringList options{QCoreApplication::translate("FritchiiUi::Home", "As in Settings")};
            int index = 0;
            for (size_t j = 0; j < choices[i].items.size(); ++j) {
                options.append(choices[i].items[j].first);
                if (own[i] && *own[i] == choices[i].items[j].second) {
                    index = static_cast<int>(j) + 1;
                }
            }
            QVariantMap entry;
            entry[QStringLiteral("choice")] = static_cast<int>(i);
            entry[QStringLiteral("label")] = choices[i].label;
            entry[QStringLiteral("options")] = options;
            entry[QStringLiteral("current")] = index;
            hero_choices.append(entry);
        }
        label.append(shown(2, static_cast<u32>(Settings::values.use_docked_mode.GetValue(true))));
        label.append(
            QStringLiteral("DLSS ") +
            shown(0, static_cast<u32>(Settings::values.nvidia_dlss_quality.GetValue(true))));
        if (Settings::values.use_speed_limit.GetValue(true) == false) {
            label.append(shown(3, 0));
        }
    }
    hero_map[QStringLiteral("label")] = label.join(QStringLiteral(" · "));
    quick->SetHero(hero_map, hero_choices, running);
}

void Home::SyncTopBar() {
    if (!top_bar) {
        return;
    }
    // A page over the home screen (multiplayer) darkens the library's button: it needs the bar.
    const bool home_shown = !list_mode && page != nullptr && !page->isHidden() &&
                            page_stack->currentWidget() == home_view &&
                            library_button->isChecked();
    // Over a running game in the main window nothing of the library shows (OnEmulationStarting).
    const bool game_shown = page != nullptr && page->isHidden() && !list_mode;
    rail->setVisible(!home_shown && !game_shown);
}

void Home::GameMenu(const QString& path, const QPoint& at) {
    u64 id = 0;
    for (const Game& game : games) {
        if (game.path == path) {
            id = game.program_id;
            break;
        }
    }
    QString title;
    for (const Game& game : games) {
        if (game.path == path) {
            title = game.title;
            break;
        }
    }
    // Cervin (owner 2026-11-30): the menu shows as a Qt Quick panel (QuickMenuPopup), which
    // owns it; the drop-down menu stays if the panel can't load.
    auto* menu = new QMenu(window);
    menu->addAction(Glyph(QStringLiteral("play"), 0xececf1, 16), tr("Play"), menu,
                    [this, path, id] { hooks.play(path, id); });
    if (quick != nullptr) {
        menu->addAction(tr("Game settings"), menu, [this, path] { OpenGame(path); });
        menu->addAction(tr("Photos"), menu, [this, path] {
            quick->select(path);
            QTimer::singleShot(0, quick, &QuickHomeBridge::photosRequested);
        });
        menu->addAction(tr("Saves"), menu,
                        [this] { ShowSavesWindow(window, hooks.emulation_running); });
    }
    menu->addSeparator();
    if (hooks.game_menu) {
        hooks.game_menu(*menu, id, path.toStdString());
    }
    menu->addSeparator();
    menu->addAction(tr("Delete Shader Cache..."), menu,
                    [this, id] { hooks.delete_shader_cache(id); });
    if (game_popup == nullptr) {
        game_popup = new QuickMenuPopup(window, {});
        game_popup->setObjectName(QStringLiteral("CervinGamePopup"));
    }
    game_popup->SetMenu(menu, title);
    if (!game_popup->PopupAt(at)) {
        menu->exec(at);
    }
}

void Home::UpdateHero() {
    const Game* game = nullptr;
    for (const Game& candidate : games) {
        if (candidate.path == hero_path) {
            game = &candidate;
            break;
        }
    }
    hero->setVisible(game != nullptr);
    if (game == nullptr) {
        return;
    }
    hero_title = game->title;
    hero_id = game->program_id;
    hero_cover->setPixmap(Rounded(game->icon, 200, 16));
    hero_kicker->setText((hero_picked ? tr("Selected") : tr("Continue")).toUpper());
    hero_name->setText(game->title);
    hero_meta->setText(GameMeta(*game));
    for (QWidget* const card : cards) {
        const bool selected = card->property("cervinPath").toString() == hero_path;
        if (card->property("selected").toBool() != selected) {
            card->setProperty("selected", selected);
            card->style()->unpolish(card);
            card->style()->polish(card);
        }
    }
    RefreshPanel();
}

QString Home::GameMeta(const HomeGame& game) const {
    QString when;
    for (const auto& [id, at] : ReadRecent()) {
        if (id == game.program_id) {
            when = tr("Last played %1").arg(AgoText(QDateTime::currentSecsSinceEpoch() - at));
            break;
        }
    }
    const QString time = game.play_time > 0
                             ? tr("%1 played in all").arg(PlayTimeText(game.play_time))
                             : tr("Never played");
    return when.isEmpty() ? time : when + QStringLiteral(" · ") + time;
}

void Home::OpenGame(const QString& path) {
    for (const Game& game : games) {
        if (game.path == path) {
            if (quick_game != nullptr) {
                quick_game->Open(game, GameMeta(game));
                page_stack->setCurrentWidget(game_view);
                return;
            }
            game_page->Open(GamePageInfo{game, GameMeta(game)});
            page_stack->setCurrentWidget(game_page);
            return;
        }
    }
}

void Home::ShowSettingsView(u64 program_id) {
    if (quick_settings == nullptr) {
        hooks.open_settings();
        return;
    }
    std::vector<std::pair<QString, u64>> list;
    for (const Game& game : games) {
        if (game.program_id != 0) {
            list.emplace_back(game.title, game.program_id);
        }
    }
    quick_settings->SetGames(std::move(list));
    // A game's own settings are on its page (owner 2026-12-06).
    if (program_id != 0) {
        for (const Game& game : games) {
            if (game.program_id == program_id) {
                OpenGame(game.path);
                return;
            }
        }
        return;
    }
    quick_settings->Reload();
    library_button->setChecked(false);
    page_stack->setCurrentWidget(settings_view);
}

void Home::OpenSettingsPage(u64 program_id) {
    if (quick_settings == nullptr) {
        hooks.open_settings();
        return;
    }
    if (hooks.emulation_running()) {
        // The game in the main window: Settings over it. In a window of its own, the main
        // window shows the home screen and Settings take their usual place.
        if (hooks.single_window()) {
            ShowSettingsOverlay();
            return;
        }
        program_id = 0;
    }
    if (list_mode || !page->isVisible()) {
        list_mode = false;
        game_list->hide();
        placeholder->hide();
        rail->show();
        page->show();
    }
    ShowSettingsView(program_id);
    SyncTopBar();
}

bool Home::SettingsOverlayShown() const {
    return settings_overlay != nullptr && settings_overlay->isVisible();
}

void Home::ShowSettingsOverlay() {
    if (settings_overlay == nullptr) {
        settings_overlay = new QWidget(window, Qt::Tool | Qt::FramelessWindowHint |
                                                   Qt::NoDropShadowWindowHint);
        settings_overlay->setObjectName(QStringLiteral("CervinSettingsOverlay"));
        auto* const layout = new QVBoxLayout(settings_overlay);
        layout->setContentsMargins(0, 0, 0, 0);
        QQuickWidget* const view = quick_settings->MakeView(settings_overlay);
        if (view == nullptr) {
            delete settings_overlay;
            settings_overlay = nullptr;
            hooks.open_settings();
            return;
        }
        view->setObjectName(QStringLiteral("CervinSettingsOverlayView"));
        layout->addWidget(view);
        window->installEventFilter(this);
        settings_overlay->installEventFilter(this);
    }
    std::vector<std::pair<QString, u64>> list;
    for (const Game& game : games) {
        if (game.program_id != 0) {
            list.emplace_back(game.title, game.program_id);
        }
    }
    quick_settings->SetGames(std::move(list));
    quick_settings->SetInGame(true);
    quick_settings->Reload();
    PlaceSettingsOverlay();
    settings_overlay->show();
    settings_overlay->raise();
    settings_overlay->activateWindow();
    if (QWidget* const view = settings_overlay->findChild<QQuickWidget*>()) {
        view->setFocus();
    }
    LOG_INFO(Frontend, "Settings: opened over the running game");
}

void Home::ShowOverlaySubPage(QWidget* sub) {
    CloseOverlaySubPage(false);
    if (sub == nullptr) {
        return;
    }
    overlay_sub = sub;
    if (QWidget* const view = settings_overlay->findChild<QWidget*>(
            QStringLiteral("CervinSettingsOverlayView"), Qt::FindDirectChildrenOnly)) {
        view->hide();
    }
    settings_overlay->layout()->addWidget(sub);
    sub->show();
    settings_overlay->activateWindow();
    sub->setFocus();
    LOG_INFO(Frontend, "Settings: a player's controls opened over the running game");
}

void Home::CloseOverlaySubPage(bool back_to_settings) {
    if (overlay_sub == nullptr) {
        return;
    }
    // Its controller leaves configuration mode, so it plays again, when the page is deleted.
    QWidget* const sub = std::exchange(overlay_sub, nullptr);
    settings_overlay->layout()->removeWidget(sub);
    sub->hide();
    sub->deleteLater();
    if (QWidget* const view = settings_overlay->findChild<QWidget*>(
            QStringLiteral("CervinSettingsOverlayView"), Qt::FindDirectChildrenOnly)) {
        view->show();
        if (back_to_settings) {
            quick_settings->Reload();
            view->setFocus();
        }
    }
}

void Home::CloseSettingsOverlay() {
    if (!SettingsOverlayShown()) {
        return;
    }
    CloseOverlaySubPage(false);
    settings_overlay->hide();
    quick_settings->SetInGame(false);
    // The keys go back to the game.
    window->activateWindow();
    if (QWidget* const central = window->centralWidget()) {
        for (QWidget* const child : central->findChildren<QWidget*>()) {
            if (child->isVisible() && child->focusPolicy() != Qt::NoFocus &&
                child->inherits("GRenderWindow")) {
                child->setFocus();
                break;
            }
        }
    }
}

void Home::PlaceSettingsOverlay() {
    if (settings_overlay == nullptr) {
        return;
    }
    QWidget* const central = window->centralWidget();
    if (central == nullptr) {
        settings_overlay->setGeometry(window->geometry());
        return;
    }
    settings_overlay->setGeometry(QRect(central->mapToGlobal(QPoint(0, 0)), central->size()));
}

void Home::OnEmulationStopping() {
    CloseSettingsOverlay();
}

void Home::ShowSettingsSubPage(QWidget* sub) {
    CloseSettingsSubPage();
    settings_sub = sub;
    page_stack->addWidget(sub);
    page_stack->setCurrentWidget(sub);
    SyncRail();
}

void Home::CloseSettingsSubPage() {
    if (settings_sub == nullptr) {
        return;
    }
    QWidget* const sub = std::exchange(settings_sub, nullptr);
    const bool shown = page_stack->currentWidget() == sub;
    page_stack->removeWidget(sub);
    sub->hide();
    sub->deleteLater();
    if (shown && settings_view != nullptr) {
        page_stack->setCurrentWidget(settings_view);
    }
    SyncRail();
}

void Home::SyncRail() {
    // Cervin (owner 2026-11-30): the rail lights the page shown, Settings included.
    const bool on_settings = settings_view != nullptr && page_stack != nullptr &&
                             (page_stack->currentWidget() == settings_view ||
                              (settings_sub != nullptr &&
                               page_stack->currentWidget() == settings_sub)) &&
                             !list_mode;
    // Checked before not checkable: a button made uncheckable drops "checked" without a signal,
    // and the Qt Quick rail follows the signal.
    if (on_settings) {
        settings_button->setCheckable(true);
        settings_button->setChecked(true);
    } else {
        settings_button->setChecked(false);
        settings_button->setCheckable(false);
    }
    library_button->setChecked(!list_mode && !on_settings);
}

void Home::ShowHomeView() {
    page_stack->setCurrentWidget(home_view);
    Refresh();
}

void Home::Select(const QString& path) {
    hero_path = path;
    hero_picked = true;
    UpdateHero();
    scroll->ensureVisible(0, 0);
}

void Home::RebuildGrid() {
    // deleteLater: a card's own click can land here.
    while (QLayoutItem* item = grid->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    cards.clear();

    const QString filter = search->text().trimmed();
    std::vector<const Game*> shown;
    for (const Game& game : games) {
        if (!filter.isEmpty() && !game.title.contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        if (tab == 1 && game.play_time == 0) {
            continue;
        }
        if (tab == 2 && !UISettings::values.favorited_ids.contains(game.program_id)) {
            continue;
        }
        shown.push_back(&game);
    }
    if (tab == 1) {
        std::stable_sort(shown.begin(), shown.end(), [](const Game* a, const Game* b) {
            return a->play_time > b->play_time;
        });
    }
    empty_note->setVisible(shown.empty() && !games.empty());
    empty_note->setText(tab == 2 && filter.isEmpty()
                            ? tr("No favourites yet: right click a game in the detailed list to "
                                 "add it.")
                            : tab == 1 && filter.isEmpty() ? tr("No game played yet.")
                                                           : tr("No game matches \"%1\".").arg(filter));

    const int available = std::max(CardWidth, scroll->viewport()->width());
    const int columns = std::max(1, (available + 20) / (CardWidth + 20));
    int index = 0;
    for (const Game* game : shown) {
        auto* card = new GameCard(grid_box);
        card->setObjectName(QStringLiteral("CervinGameCard"));
        card->setProperty("cervinPath", game->path);
        card->setProperty("selected", game->path == hero_path);
        card->setFixedWidth(CardWidth);
        card->setCursor(Qt::PointingHandCursor);
        card->setToolTip(game->title);
        auto* card_layout = new QVBoxLayout(card);
        card_layout->setContentsMargins(0, 0, 0, 0);
        card_layout->setSpacing(10);
        auto* cover = new QLabel(card);
        cover->setObjectName(QStringLiteral("CervinCardCover"));
        cover->setPixmap(Rounded(game->icon, CardCover, 14));
        cover->setFixedSize(CardCover + 6, CardCover + 6);
        cover->setAlignment(Qt::AlignCenter);
        card_layout->addWidget(cover);
        auto* name = new QLabel(card);
        name->setObjectName(QStringLiteral("CervinCardName"));
        name->setText(name->fontMetrics().elidedText(game->title, Qt::ElideRight, CardWidth - 4));
        card_layout->addWidget(name);
        auto* meta = new QLabel(PlayTimeText(game->play_time), card);
        meta->setObjectName(QStringLiteral("CervinCardMeta"));
        card_layout->addWidget(meta);
        card->on_click = [this, path = game->path] { OpenGame(path); };
        card->on_menu = [this, path = game->path, id = game->program_id](const QPoint& at) {
            QMenu menu;
            menu.addAction(Glyph(QStringLiteral("play"), 0xececf1, 16), tr("Play"), &menu,
                           [this, path, id] { hooks.play(path, id); });
            menu.addSeparator();
            if (hooks.game_menu) {
                hooks.game_menu(menu, id, path.toStdString());
            }
            menu.addSeparator();
            menu.addAction(tr("Delete Shader Cache..."), &menu,
                           [this, id] { hooks.delete_shader_cache(id); });
            menu.exec(at);
        };
        grid->addWidget(card, index / columns, index % columns);
        cards.push_back(card);
        ++index;
    }
}

void Home::RefreshPanel() {
    while (QLayoutItem* item = panel_layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        } else if (QLayout* child = item->layout()) {
            while (QLayoutItem* inner = child->takeAt(0)) {
                if (QWidget* widget = inner->widget()) {
                    widget->hide();
                    widget->deleteLater();
                }
                delete inner;
            }
        }
        delete item;
    }
    panel->setVisible(hero_id != 0);
    if (hero_id == 0) {
        return;
    }

    auto* title = new QLabel(tr("This game's settings"), panel);
    title->setObjectName(QStringLiteral("CervinPanelTitle"));
    panel_layout->addWidget(title);

    const bool running = hooks.emulation_running();
    auto* note = new QLabel(running ? tr("Close the game to change them here.")
                                    : tr("Only this game. \"As in Settings\" follows your main "
                                         "settings."),
                            panel);
    note->setObjectName(QStringLiteral("CervinPanelNote"));
    note->setWordWrap(true);
    panel_layout->addWidget(note);

    using Settings::values;
    std::vector<QuickChoice> choices;
    choices.push_back(MakeChoice(
        tr("DLSS priority"),
        {{tr("Picture (base at 2/3)"), static_cast<u32>(Settings::NvidiaDlssQuality::Quality)},
         {tr("Balanced (base at 58%)"), static_cast<u32>(Settings::NvidiaDlssQuality::Balanced)},
         {tr("FPS (base at half)"), static_cast<u32>(Settings::NvidiaDlssQuality::Performance)},
         {tr("Max FPS (base at a third)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::UltraPerformance)},
         {tr("Edges only (DLAA): no FPS gain"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Native)},
         {tr("Auto (from the game's size)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Automatic)}},
        values.nvidia_dlss_quality));
    choices.push_back(MakeChoice(
        tr("DLSS model"),
        {{tr("Automatic (recommended)"), static_cast<u32>(Settings::DlssPreset::Auto)},
         {tr("K: the all-rounder"), static_cast<u32>(Settings::DlssPreset::K)},
         {tr("M: for a small base (FPS)"), static_cast<u32>(Settings::DlssPreset::M)},
         {tr("L: 4K from a very small base"), static_cast<u32>(Settings::DlssPreset::L)},
         {tr("J: a bit sharper than K"), static_cast<u32>(Settings::DlssPreset::J)}},
        values.nvidia_dlss_preset));
    choices.push_back(MakeChoice(
        tr("Console mode"),
        {{tr("TV (sharper)"), static_cast<u32>(Settings::ConsoleMode::Docked)},
         {tr("Handheld (smaller picture, more FPS)"),
          static_cast<u32>(Settings::ConsoleMode::Handheld)}},
        values.use_docked_mode));
    choices.push_back(MakeChoice(tr("Speed limit"),
                                 {{tr("Normal speed"), 1U}, {tr("No limit (fast forward)"), 0U}},
                                 values.use_speed_limit));

    // The game's own values: read once with its settings loaded.
    std::vector<std::optional<u32>> current(choices.size());
    bool mkw_recommended = true;
    if (hooks.with_game_settings && !running) {
        hooks.with_game_settings(hero_id, [&] {
            for (size_t i = 0; i < choices.size(); ++i) {
                current[i] = choices[i].read();
            }
            mkw_recommended = Settings::values.mkw_recommended.GetValue();
            return false;
        });
    }

    auto* cells = new QGridLayout;
    cells->setHorizontalSpacing(12);
    cells->setVerticalSpacing(4);
    for (size_t i = 0; i < choices.size(); ++i) {
        auto* label = new QLabel(choices[i].label, panel);
        label->setObjectName(QStringLiteral("CervinPanelLabel"));
        auto* combo = new QComboBox(panel);
        combo->addItem(tr("As in Settings"));
        for (const auto& [text, value] : choices[i].items) {
            combo->addItem(text, value);
        }
        if (current[i]) {
            const int row = combo->findData(*current[i]);
            combo->setCurrentIndex(row >= 0 ? row : 0);
        }
        combo->setMinimumWidth(0);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setEnabled(!running && static_cast<bool>(hooks.with_game_settings));
        connect(combo, QOverload<int>::of(&QComboBox::activated), this,
                [this, combo, write = choices[i].write](int row) {
                    const std::optional<u32> value =
                        row <= 0 ? std::nullopt
                                 : std::optional<u32>{combo->itemData(row).toUInt()};
                    hooks.with_game_settings(hero_id, [&] {
                        write(value);
                        return true;
                    });
                });
        const int r = static_cast<int>(i / 2) * 2;
        const int c = static_cast<int>(i % 2);
        cells->addWidget(label, r, c);
        cells->addWidget(combo, r + 1, c);
    }
    panel_layout->addLayout(cells);

    if (hero_id == Settings::MarioKartWorldProgramId && !mkw_recommended) {
        auto* reco = new QPushButton(tr("Recommended settings for this game..."), panel);
        reco->setObjectName(QStringLiteral("CervinPanelReco"));
        reco->setCursor(Qt::PointingHandCursor);
        connect(reco, &QPushButton::clicked, this, [this] {
            hooks.game_settings(hero_id, hero_path.toStdString());
            Refresh();
        });
        panel_layout->addWidget(reco);
    }
}

void Home::ShowHome() {
    list_mode = false;
    game_list->hide();
    placeholder->hide();
    page->show();
    page_stack->setCurrentWidget(home_view);
    library_button->setChecked(true);
    if (top_bar) {
        SyncTopBar();
    } else {
        rail->show();
    }
    // Cervin (2026-11-30, as the mockup): no status bar over the home screen; it comes back
    // with a game when the player has it on (OnEmulationStarting).
    if (quick != nullptr) {
        window->statusBar()->hide();
    }
    Refresh();
}

void Home::ShowList() {
    list_mode = true;
    page->hide();
    rail->show();
    library_button->setChecked(false);
    if (hooks.game_list_empty()) {
        placeholder->show();
    } else {
        game_list->show();
    }
}

void Home::Restore() {
    // A restart shows the list for a moment, and nothing may cover a running game.
    if (hooks.single_window() && hooks.emulation_running()) {
        return;
    }
    if (list_mode) {
        rail->show();
        page->hide();
    } else {
        ShowHome();
    }
}

void Home::OnEmulationStarting() {
    QTimer::singleShot(5000, this, &Home::RecordRunningGame);
    CloseSettingsSubPage(); // a controller left in configuration mode would not play

    if (quick != nullptr && UISettings::values.show_status_bar.GetValue()) {
        window->statusBar()->show();
    }
    if (!hooks.single_window()) {
        return;
    }
    rail->hide();
    page->hide();
}

std::optional<HomeGame> Home::FindGame(u64 program_id) const {
    for (const Game& game : games) {
        if (game.program_id == program_id) {
            return game;
        }
    }
    return std::nullopt;
}

void Home::RecordRunningGame() {
    if (QtCommon::system == nullptr || !QtCommon::system->IsPoweredOn()) {
        return;
    }
    const u64 program_id = QtCommon::system->GetApplicationProcessProgramID();
    if (program_id != 0) {
        WriteRecent(program_id);
    }
}

bool Home::eventFilter(QObject* watched, QEvent* event) {
    // The main window shows its game list (start up, a game stopped, the list filled): show the
    // home page instead, unless the player asked for the full list.
    if (event->type() == QEvent::Show && (watched == game_list || watched == placeholder)) {
        QTimer::singleShot(0, this, &Home::Restore);
    }
    // Settings over a game follow the main window.
    if (watched == window && SettingsOverlayShown() &&
        (event->type() == QEvent::Move || event->type() == QEvent::Resize ||
         event->type() == QEvent::WindowStateChange)) {
        QTimer::singleShot(0, this, &Home::PlaceSettingsOverlay);
    }
    // Closed by Windows (Alt+F4) as by its own Back: a player's controls left open there would
    // keep that controller out of the game.
    if ((watched == window && event->type() == QEvent::Hide) ||
        (settings_overlay != nullptr && watched == settings_overlay &&
         event->type() == QEvent::Close)) {
        CloseSettingsOverlay();
    }
    // Cervin: the grid's width changed: lay the cards out again (once the resizing settles).
    if (event->type() == QEvent::Resize && scroll != nullptr && watched == scroll->viewport() &&
        layout_timer != nullptr) {
        layout_timer->start();
    }
    return QObject::eventFilter(watched, event);
}

} // namespace FritchiiUi
