// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/multiplayer_look.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFrame>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QQuickWidget>
#include <QSet>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTextEdit>
#include <QTimer>
#include <QTreeView>

#include "common/logging.h"
#include "common/settings.h"
#include "common/string_util.h"
#include "core/core.h"
#include "core/hle/service/acc/profile_manager.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/quick_form.h"
#include "yuzu/fritchii/quick_room.h"
#include "yuzu/fritchii/quick_rooms.h"

namespace FritchiiUi {
namespace {

Core::System* g_system = nullptr;
/// A name to give the profile once the running game stops (the profile can't change while a
/// game runs: the settings' user page is locked then too).
std::optional<std::string> g_pending_name;
/// "nickname\nprofile name" pairs the player chose to keep, for this session.
QSet<QString> g_kept_names;

constexpr std::array<const char*, 8> PlayerColors{"#a78bfa", "#f59e0b", "#38bdf8", "#f472b6",
                                                  "#4ade80", "#fb923c", "#2dd4bf", "#e879f9"};

/// One colour per nickname, the same in the chat and the player list.
QColor PlayerColor(const QString& nickname) {
    return QColor(QString::fromLatin1(PlayerColors[qHash(nickname) % PlayerColors.size()]));
}

QString ProfileName() {
    if (g_system == nullptr) {
        return {};
    }
    auto& manager = g_system->GetProfileManager();
    const auto user = manager.GetUser(Settings::values.current_user.GetValue());
    Service::Account::ProfileBase profile{};
    if (!user.has_value() || !manager.GetProfileBase(*user, profile)) {
        return {};
    }
    return QString::fromStdString(Common::StringFromFixedZeroTerminatedBuffer(
        reinterpret_cast<const char*>(profile.username.data()), profile.username.size()));
}

bool RenameProfile(const std::string& name) {
    if (g_system == nullptr) {
        return false;
    }
    auto& manager = g_system->GetProfileManager();
    const auto user = manager.GetUser(Settings::values.current_user.GetValue());
    Service::Account::ProfileBase profile{};
    if (!user.has_value() || !manager.GetProfileBase(*user, profile)) {
        return false;
    }
    // At most the 32 bytes of the profile, never cutting a UTF-8 character in two.
    std::size_t length = (std::min)(name.size(), profile.username.size());
    while (length > 0 && length < name.size() &&
           (static_cast<unsigned char>(name[length]) & 0xC0) == 0x80) {
        --length;
    }
    std::fill(profile.username.begin(), profile.username.end(), u8{0});
    for (std::size_t i = 0; i < length; ++i) {
        profile.username[i] = static_cast<u8>(name[i]);
    }
    if (!manager.SetProfileBase(*user, profile)) {
        return false;
    }
    manager.WriteUserSaveFile();
    LOG_INFO(Frontend, "Profile name set to the room nickname '{}'", name.substr(0, length));
    return true;
}

/// Renames the profile now, or as soon as the running game stops.
void RenameProfileWhenFree(const std::string& name) {
    if (g_system == nullptr) {
        return;
    }
    if (!g_system->IsPoweredOn()) {
        g_pending_name.reset();
        RenameProfile(name);
        return;
    }
    const bool waiting = g_pending_name.has_value();
    g_pending_name = name;
    if (waiting) {
        return;
    }
    auto* timer = new QTimer(qApp);
    timer->setInterval(1000);
    QObject::connect(timer, &QTimer::timeout, timer, [timer] {
        if (g_system == nullptr || g_system->IsPoweredOn()) {
            return;
        }
        if (g_pending_name.has_value()) {
            RenameProfile(*g_pending_name);
            g_pending_name.reset();
        }
        timer->deleteLater();
    });
    timer->start();
}

/// The player list's rows: a round avatar with the initial, the nickname (and "You"), the game.
class PlayerDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    // chat_room.cpp's PlayerListItem roles.
    static constexpr int NicknameRole = Qt::UserRole + 1;
    static constexpr int GameNameRole = Qt::UserRole + 4;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override {
        return {220, 56};
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect row = option.rect.adjusted(4, 2, -4, -2);
        if (option.state & (QStyle::State_MouseOver | QStyle::State_Selected)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0x1f, 0x1f, 0x24));
            painter->drawRoundedRect(row, 10, 10);
        }
        const QString nickname = index.data(NicknameRole).toString();
        const QString game = index.data(GameNameRole).toString();
        const QRect avatar(row.left() + 10, row.center().y() - 18, 36, 36);
        painter->setPen(Qt::NoPen);
        painter->setBrush(PlayerColor(nickname));
        painter->drawEllipse(avatar);
        QFont initial_font = option.font;
        initial_font.setPixelSize(15);
        initial_font.setBold(true);
        painter->setFont(initial_font);
        painter->setPen(QColor(0x11, 0x11, 0x13));
        painter->drawText(avatar, Qt::AlignCenter, nickname.left(1).toUpper());

        const int x = avatar.right() + 12;
        const int width = (std::max)(0, row.right() - x - 8);
        QFont name_font = option.font;
        name_font.setPixelSize(14);
        name_font.setWeight(QFont::DemiBold);
        const QFontMetrics name_metrics(name_font);
        const bool you = option.widget != nullptr &&
                         option.widget->property("cervinSelf").toString() == nickname;
        const QString you_text = QObject::tr("You");
        QFont badge_font = option.font;
        badge_font.setPixelSize(11);
        badge_font.setWeight(QFont::DemiBold);
        const QFontMetrics badge_metrics(badge_font);
        const int badge_width = you ? badge_metrics.horizontalAdvance(you_text) + 14 : 0;
        const QString name = name_metrics.elidedText(nickname, Qt::ElideRight,
                                                     (std::max)(0, width - badge_width - 8));
        painter->setFont(name_font);
        painter->setPen(QColor(0xec, 0xec, 0xf1));
        painter->drawText(QPoint(x, row.center().y() - 4), name);
        if (you) {
            const QRect badge(x + name_metrics.horizontalAdvance(name) + 8,
                              row.center().y() - 4 - name_metrics.ascent() + 1, badge_width,
                              badge_metrics.height() + 4);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0x2b, 0x26, 0x40));
            painter->drawRoundedRect(badge, 6, 6);
            painter->setFont(badge_font);
            painter->setPen(QColor(0xc4, 0xb5, 0xfd));
            painter->drawText(badge, Qt::AlignCenter, you_text);
        }
        QFont game_font = option.font;
        game_font.setPixelSize(12);
        painter->setFont(game_font);
        painter->setPen(QColor(0x9a, 0x9a, 0xa8));
        painter->drawText(QPoint(x, row.center().y() + 15),
                          QFontMetrics(game_font).elidedText(game, Qt::ElideRight, width));
        painter->restore();
    }
};

QPushButton* AddButton(QBoxLayout* layout, QWidget* parent, const QString& text,
                       const char* role) {
    auto* button = new QPushButton(text, parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    if (role != nullptr) {
        button->setProperty(role, true);
    }
    layout->addWidget(button);
    return button;
}

/// The main window's multiplayer action (View Lobby, Start Room...), for buttons on the pages.
void TriggerMainAction(QWidget* page, const char* name) {
    QWidget* const main = page->isWindow() ? page->parentWidget() : page->window();
    QAction* action = main != nullptr
                          ? main->window()->findChild<QAction*>(QLatin1String(name))
                          : nullptr;
    // Wherever the page hangs (over a game it is a window of its own), the action lives in the
    // main window: look there too (2026-12-06: Create a room did nothing beside the menu).
    for (QWidget* const top : QApplication::topLevelWidgets()) {
        if (action != nullptr) {
            break;
        }
        action = top->findChild<QAction*>(QLatin1String(name));
    }
    if (action != nullptr) {
        action->trigger();
    }
}

void RefreshNameBanner(QDialog* room) {
    auto* const banner = room->findChild<QFrame*>(QStringLiteral("CervinNameBanner"));
    if (banner == nullptr || banner->property("cervinDone").toBool()) {
        return;
    }
    const QString nickname = room->property("cervinNickname").toString();
    const QString profile =
        g_pending_name ? QString::fromStdString(*g_pending_name) : ProfileName();
    const bool show = g_system != nullptr && !nickname.isEmpty() && !profile.isEmpty() &&
                      nickname != profile &&
                      !g_kept_names.contains(nickname + QLatin1Char('\n') + profile);
    if (show) {
        banner->findChild<QLabel*>(QStringLiteral("CervinBannerTitle"))
            ->setText(QObject::tr("In game, you are called \"%1\"").arg(profile));
        banner->findChild<QLabel*>(QStringLiteral("CervinBannerText"))
            ->setText(QObject::tr("Your nickname in this room is \"%1\". Games show the name of "
                                  "your Switch profile.")
                          .arg(nickname));
        banner->findChild<QPushButton*>(QStringLiteral("CervinBannerKeep"))
            ->setText(QObject::tr("Keep %1").arg(profile));
        banner->findChild<QPushButton*>(QStringLiteral("CervinBannerUse"))
            ->setText(QObject::tr("Use \"%1\" in game").arg(nickname));
    }
    banner->setVisible(show);
}

QFrame* MakeNameBanner(QDialog* room) {
    auto* banner = new QFrame(room);
    banner->setObjectName(QStringLiteral("CervinNameBanner"));
    auto* row = new QHBoxLayout(banner);
    row->setContentsMargins(16, 12, 14, 12);
    row->setSpacing(14);
    auto* icon = new QLabel(banner);
    icon->setObjectName(QStringLiteral("CervinBannerIcon"));
    icon->setPixmap(IconTinted(QStringLiteral("user"), QColor(0xc4, 0xb5, 0xfd), 19).pixmap(19));
    icon->setFixedSize(36, 36);
    icon->setAlignment(Qt::AlignCenter);
    row->addWidget(icon);
    auto* texts = new QVBoxLayout;
    texts->setSpacing(2);
    auto* title = new QLabel(banner);
    title->setObjectName(QStringLiteral("CervinBannerTitle"));
    auto* text = new QLabel(banner);
    text->setObjectName(QStringLiteral("CervinBannerText"));
    text->setWordWrap(true);
    texts->addWidget(title);
    texts->addWidget(text);
    row->addLayout(texts, 1);
    auto* keep = AddButton(row, banner, {}, nullptr);
    keep->setObjectName(QStringLiteral("CervinBannerKeep"));
    auto* use = AddButton(row, banner, {}, "cervinPrimary");
    use->setObjectName(QStringLiteral("CervinBannerUse"));

    QObject::connect(keep, &QPushButton::clicked, banner, [room, banner] {
        g_kept_names.insert(room->property("cervinNickname").toString() + QLatin1Char('\n') +
                            ProfileName());
        banner->hide();
    });
    QObject::connect(use, &QPushButton::clicked, banner, [room, banner, title, text, keep, use] {
        const QString nickname = room->property("cervinNickname").toString();
        const bool running = g_system != nullptr && g_system->IsPoweredOn();
        RenameProfileWhenFree(nickname.toStdString());
        title->setText(QObject::tr("Done: in game you will be \"%1\"").arg(nickname));
        text->setText(running ? QObject::tr("Applied when you stop this game: the next time it "
                                            "starts, it uses your nickname.")
                              : QObject::tr("Games started from now on use your nickname."));
        keep->hide();
        use->hide();
        banner->setProperty("cervinDone", true);
        QTimer::singleShot(8000, banner, [banner, keep, use] {
            banner->hide();
            banner->setProperty("cervinDone", false);
            keep->show();
            use->show();
        });
    });
    banner->hide();
    return banner;
}

} // namespace

void OpenMultiplayer(QWidget* any) {
    // The actions live in the main window (the game may show in a window of its own).
    QWidget* main = any != nullptr ? any->window() : nullptr;
    if (main == nullptr || main->findChild<QAction*>(QStringLiteral("action_View_Lobby")) == nullptr) {
        main = nullptr;
        for (QWidget* const top : QApplication::topLevelWidgets()) {
            if (top->findChild<QAction*>(QStringLiteral("action_View_Lobby")) != nullptr) {
                main = top;
                break;
            }
        }
    }
    if (main == nullptr) {
        return;
    }
    auto* const room = main->findChild<QAction*>(QStringLiteral("action_Show_Room"));
    auto* const lobby = main->findChild<QAction*>(QStringLiteral("action_View_Lobby"));
    if (room != nullptr && room->isEnabled()) {
        room->trigger();
    } else if (lobby != nullptr) {
        lobby->trigger();
    }
}

void SetMultiplayerSystem(Core::System* system) {
    g_system = system;
}

void StyleRoomPage(QDialog* room) {
    auto* const top = qobject_cast<QBoxLayout*>(room->layout());
    if (top == nullptr) {
        return;
    }
    // The page header's right side: the connection state, Moderation and Leave Room (red).
    auto* actions = new QWidget(room);
    auto* actions_row = new QHBoxLayout(actions);
    actions_row->setContentsMargins(0, 0, 0, 0);
    actions_row->setSpacing(10);
    auto* status = new QLabel(QStringLiteral("●  ") + QObject::tr("Connected"), actions);
    status->setObjectName(QStringLiteral("CervinRoomStatus"));
    actions_row->addWidget(status);
    if (auto* const moderation = room->findChild<QPushButton*>(QStringLiteral("moderation"))) {
        moderation->setCursor(Qt::PointingHandCursor);
        actions_row->addWidget(moderation);
    }
    if (auto* const leave = room->findChild<QPushButton*>(QStringLiteral("disconnect"))) {
        leave->setProperty("cervinDanger", true);
        leave->setIcon(IconTinted(QStringLiteral("leave"), QColor(0xfc, 0xa5, 0xa5), 17));
        leave->setCursor(Qt::PointingHandCursor);
        actions_row->addWidget(leave);
    }
    room->setProperty("cervinPageActions", QVariant::fromValue<QObject*>(actions));
    // Over a game the room is a panel on the right (PlacePage), the game beside it.
    room->setProperty("cervinSidePanel", true);
    if (auto* const description = room->findChild<QLabel*>(QStringLiteral("description"))) {
        description->setObjectName(QStringLiteral("CervinRoomDescription"));
        description->setWordWrap(true);
    }
    top->insertWidget(0, MakeNameBanner(room));

    QWidget* const chat = room->findChild<QWidget*>(QStringLiteral("chat"));
    auto* const chat_row = chat != nullptr ? qobject_cast<QBoxLayout*>(chat->layout()) : nullptr;
    if (chat_row == nullptr) {
        return;
    }
    chat_row->setContentsMargins(0, 0, 0, 0);
    chat_row->setSpacing(16);
    if (auto* const history = chat->findChild<QTextEdit*>(QStringLiteral("chat_history"))) {
        history->setProperty("cervinCard", true);
    }
    if (auto* const message = chat->findChild<QLineEdit*>(QStringLiteral("chat_message"))) {
        message->setPlaceholderText(QObject::tr("Write a message... (@name to mention)"));
        message->setMinimumHeight(42);
    }
    if (auto* const send = chat->findChild<QPushButton*>(QStringLiteral("send_message"))) {
        send->setProperty("cervinPrimary", true);
        send->setText(QObject::tr("Send"));
        send->setIcon(Glyph(QStringLiteral("send"), 0x16121f, 17));
        send->setCursor(Qt::PointingHandCursor);
        send->setMinimumHeight(42);
    }
    // The player list: a card on the right with its title and count.
    if (auto* const players = chat->findChild<QTreeView*>(QStringLiteral("player_view"))) {
        auto* card = new QFrame(chat);
        card->setProperty("cervinCard", true);
        card->setMinimumWidth(260);
        card->setMaximumWidth(340);
        auto* column = new QVBoxLayout(card);
        column->setContentsMargins(8, 12, 8, 8);
        column->setSpacing(6);
        auto* title_row = new QHBoxLayout;
        title_row->setContentsMargins(10, 0, 10, 0);
        auto* title = new QLabel(QObject::tr("Players"), card);
        title->setObjectName(QStringLiteral("CervinCardTitle"));
        auto* count = new QLabel(card);
        count->setObjectName(QStringLiteral("CervinPlayerCount"));
        title_row->addWidget(title);
        title_row->addStretch();
        title_row->addWidget(count);
        column->addLayout(title_row);
        chat_row->removeWidget(players);
        column->addWidget(players, 1);
        chat_row->addWidget(card);
        chat_row->setStretch(chat_row->indexOf(card), 0);
        for (int i = 0; i < chat_row->count(); ++i) {
            if (chat_row->itemAt(i)->widget() != card) {
                chat_row->setStretch(i, 1);
            }
        }
        players->setProperty("cervinPlayers", true);
        players->setHeaderHidden(true);
        players->setRootIsDecorated(false);
        players->setIndentation(0);
        players->setMouseTracking(true);
        players->setItemDelegate(new PlayerDelegate(players));
    }

    // Cervin (owner 2026-11-30): the chat and the players in Qt Quick over the classic chat,
    // which stays hidden to receive and send.
    auto* bridge = new QuickRoomBridge(chat);
    if (QQuickWidget* const view = bridge->MakeView(room)) {
        if (top->replaceWidget(chat, view, Qt::FindChildrenRecursively) != nullptr) {
            chat->hide();
            room->setProperty("cervinRoomBridge", QVariant::fromValue<QObject*>(bridge));
            for (QBoxLayout* const box : room->findChildren<QBoxLayout*>()) {
                if (const int at = box->indexOf(view); at >= 0) {
                    box->setStretch(at, 1);
                }
            }
        } else {
            delete view;
        }
    }
}

void UpdateRoomPage(QDialog* room, const QString& name, const QString& game, int members,
                    int slot_count, const QString& nickname) {
    if (auto* const bridge =
            qobject_cast<QuickRoomBridge*>(room->property("cervinRoomBridge").value<QObject*>())) {
        bridge->SetSelf(nickname, slot_count);
    }
    SetPageHeading(room, name,
                   game.isEmpty()
                       ? QObject::tr("%1 / %2 players").arg(members).arg(slot_count)
                       : QObject::tr("%1 · %2 / %3 players").arg(game).arg(members).arg(slot_count));
    if (auto* const count = room->findChild<QLabel*>(QStringLiteral("CervinPlayerCount"))) {
        count->setText(QStringLiteral("%1 / %2").arg(members).arg(slot_count));
    }
    if (auto* const players = room->findChild<QTreeView*>(QStringLiteral("player_view"))) {
        players->setProperty("cervinSelf", nickname);
        players->viewport()->update();
    }
    if (auto* const description =
            room->findChild<QLabel*>(QStringLiteral("CervinRoomDescription"))) {
        description->setVisible(!description->text().isEmpty());
    }
    room->setProperty("cervinNickname", nickname);
    RefreshNameBanner(room);
}

void StyleLobbyPage(QDialog* lobby) {
    SetPageHeading(lobby, QObject::tr("Multiplayer"),
                   QObject::tr("Join a public room or create your own."));
    auto* actions = new QWidget(lobby);
    auto* actions_row = new QHBoxLayout(actions);
    actions_row->setContentsMargins(0, 0, 0, 0);
    actions_row->setSpacing(10);
    auto* direct = AddButton(actions_row, actions, QObject::tr("Join by address"), nullptr);
    QObject::connect(direct, &QPushButton::clicked, lobby,
                     [lobby] { TriggerMainAction(lobby, "action_Connect_To_Room"); });
    auto* create = AddButton(actions_row, actions, QObject::tr("Create a room"), "cervinPrimary");
    create->setIcon(Glyph(QStringLiteral("plus"), 0x16121f, 16));
    QObject::connect(create, &QPushButton::clicked, lobby,
                     [lobby] { TriggerMainAction(lobby, "action_Start_Room"); });
    lobby->setProperty("cervinPageActions", QVariant::fromValue<QObject*>(actions));

    if (auto* const label = lobby->findChild<QLabel*>(QStringLiteral("label"))) {
        label->setText(QObject::tr("Playing as"));
    }
    if (auto* const label = lobby->findChild<QLabel*>(QStringLiteral("label_2"))) {
        label->hide();
    }
    if (auto* const search = lobby->findChild<QLineEdit*>(QStringLiteral("search"))) {
        search->setPlaceholderText(QObject::tr("Search a room or a game"));
        search->setMinimumWidth(240);
    }
    for (const char* const name : {"games_owned", "hide_empty", "hide_full"}) {
        if (auto* const chip = lobby->findChild<QCheckBox*>(QLatin1String(name))) {
            chip->setProperty("cervinChip", true);
            chip->setCursor(Qt::PointingHandCursor);
        }
    }
    auto* const rooms = lobby->findChild<QTreeView*>(QStringLiteral("room_list"));
    auto* const refresh = lobby->findChild<QPushButton*>(QStringLiteral("refresh_list"));
    if (rooms == nullptr || refresh == nullptr) {
        return;
    }
    rooms->setProperty("cervinRooms", true);
    // Refresh was the dialog's default button (violet): Join is the one action in violet now.
    refresh->setDefault(false);
    refresh->setAutoDefault(false);
    rooms->setAlternatingRowColors(false);
    // Join next to Refresh, for the selected room (as a double click on it).
    for (QBoxLayout* const row : lobby->findChildren<QBoxLayout*>()) {
        const int at = row->indexOf(refresh);
        if (at < 0) {
            continue;
        }
        auto* join = new QPushButton(QObject::tr("Join"), lobby);
        join->setProperty("cervinPrimary", true);
        join->setCursor(Qt::PointingHandCursor);
        join->setAutoDefault(false);
        join->setEnabled(false);
        row->insertWidget(at + 1, join);
        QObject::connect(join, &QPushButton::clicked, rooms, [rooms] {
            const QModelIndex index = rooms->currentIndex();
            if (index.isValid()) {
                emit rooms->doubleClicked(index);
            }
        });
        if (auto* const selection = rooms->selectionModel()) {
            QObject::connect(selection, &QItemSelectionModel::currentChanged, join,
                             [join](const QModelIndex& current) {
                                 join->setEnabled(current.isValid());
                             });
        }
        break;
    }
    // Cervin (owner 2026-11-30): the rooms as cards in Qt Quick, each with its Join button, in
    // place of the table (kept, hidden: its model and double click still do the work).
    auto* bridge = new QuickRoomsBridge(rooms);
    if (QQuickWidget* const view = bridge->MakeView(lobby)) {
        if (lobby->layout() != nullptr &&
            lobby->layout()->replaceWidget(rooms, view, Qt::FindChildrenRecursively) != nullptr) {
            rooms->hide();
            // The cards take the room the table had.
            for (QBoxLayout* const box : lobby->findChildren<QBoxLayout*>()) {
                if (const int at = box->indexOf(view); at >= 0) {
                    box->setStretch(at, 1);
                }
            }
            for (QPushButton* const button : lobby->findChildren<QPushButton*>()) {
                if (button->text() == QObject::tr("Join") && button->property("cervinPrimary").toBool()) {
                    button->hide();
                }
            }
        } else {
            delete view;
        }
    }
}

void StyleHostPage(QDialog* host) {
    SetPageHeading(host, QObject::tr("Create a room"));
    if (auto* const button = host->findChild<QPushButton*>(QStringLiteral("host"))) {
        button->setProperty("cervinPrimary", true);
        button->setCursor(Qt::PointingHandCursor);
    }
    if (auto* const label = host->findChild<QLabel*>(QStringLiteral("label_6"))) {
        label->setText(QObject::tr("Nickname"));
    }
    // Cervin (owner 2026-11-30): the form in Qt Quick, over the classic widgets.
    auto* const form = new QuickFormBridge(
        host, QObject::tr("Your friends find a public room in the room list; an unlisted one, "
                          "with your address and port."));
    const auto widget = [host](const char* name) {
        return host->findChild<QWidget*>(QString::fromLatin1(name));
    };
    form->AddField(QStringLiteral("room_name"), QObject::tr("Room name"), widget("room_name"));
    form->AddField(QStringLiteral("username"), QObject::tr("Nickname"), widget("username"));
    form->AddField(QStringLiteral("game_list"), QObject::tr("Game"), widget("game_list"));
    form->AddField(QStringLiteral("host_type"), QObject::tr("Visibility"), widget("host_type"));
    if (auto* const password = host->findChild<QLineEdit*>(QStringLiteral("password"))) {
        password->setPlaceholderText({}); // said under the field instead
    }
    form->AddField(QStringLiteral("password"), QObject::tr("Password"), widget("password"),
                   QObject::tr("Leave blank for a room open to everyone."));
    form->AddField(QStringLiteral("port"), QObject::tr("Port"), widget("port"));
    form->AddField(QStringLiteral("max_player"), QObject::tr("Players at most"),
                   widget("max_player"));
    form->AddField(QStringLiteral("room_description"), QObject::tr("Description"),
                   widget("room_description"), {}, true);
    form->AddField(QStringLiteral("load_ban_list"), {}, widget("load_ban_list"), {}, true);
    form->AddAction(QStringLiteral("host"),
                    host->findChild<QAbstractButton*>(QStringLiteral("host")), true);
    if (!form->Install()) {
        delete form;
    }
}

void StyleDirectConnectPage(QDialog* page) {
    SetPageHeading(page, QObject::tr("Join by address"));
    if (auto* const button = page->findChild<QPushButton*>(QStringLiteral("connect"))) {
        button->setProperty("cervinPrimary", true);
        button->setCursor(Qt::PointingHandCursor);
    }
    auto* const form = new QuickFormBridge(
        page, QObject::tr("Join a room with the address and port its host gave you."));
    const auto widget = [page](const char* name) {
        return page->findChild<QWidget*>(QString::fromLatin1(name));
    };
    form->AddField(QStringLiteral("ip"), QObject::tr("Address"), widget("ip"));
    form->AddField(QStringLiteral("port"), QObject::tr("Port"), widget("port"));
    form->AddField(QStringLiteral("nickname"), QObject::tr("Nickname"), widget("nickname"));
    form->AddField(QStringLiteral("password"), QObject::tr("Password"), widget("password"),
                   QObject::tr("Only if the room has one."));
    form->AddAction(QStringLiteral("connect"),
                    page->findChild<QAbstractButton*>(QStringLiteral("connect")), true);
    if (!form->Install()) {
        delete form;
    }
}

void StyleModerationPage(QDialog* page) {
    SetPageHeading(page, QObject::tr("Moderation"));
    auto* const form = new QuickFormBridge(
        page, QObject::tr("The nicknames and addresses banned from your room. Pick one to let it "
                          "back in."));
    form->AddField(QStringLiteral("ban_list_view"), {},
                   page->findChild<QWidget*>(QStringLiteral("ban_list_view")),
                   QObject::tr("Nobody is banned."), true);
    form->AddAction(QStringLiteral("refresh"),
                    page->findChild<QAbstractButton*>(QStringLiteral("refresh")));
    form->AddAction(QStringLiteral("unban"),
                    page->findChild<QAbstractButton*>(QStringLiteral("unban")), true);
    if (auto* const buttons = page->findChild<QDialogButtonBox*>(QStringLiteral("buttonBox"))) {
        if (QPushButton* const done = buttons->button(QDialogButtonBox::Ok)) {
            done->setText(QObject::tr("Done"));
            form->AddAction(QStringLiteral("done"), done);
        }
    }
    if (!form->Install()) {
        delete form;
    }
}

QString ChatMessageHtml(const QString& time, const QString& nickname, const QString& name,
                        const QString& message, bool ping) {
    QuickRoomBridge::Post({{QStringLiteral("kind"), QStringLiteral("chat")},
                           {QStringLiteral("time"), time},
                           {QStringLiteral("name"), name},
                           {QStringLiteral("text"), message},
                           {QStringLiteral("ping"), ping},
                           {QStringLiteral("color"), PlayerColor(nickname).name()}});
    const QString block =
        ping ? QStringLiteral("margin-top:10px; background-color:#221d36;")
             : QStringLiteral("margin-top:10px;");
    return QStringLiteral("<p style='%1'><span style='color:%2; font-weight:600'>%3</span>"
                          "&nbsp;&nbsp;<span style='color:#9a9aa8; font-size:small'>%4</span><br>"
                          "<span style='color:#dcdce4'>%5</span></p>")
        .arg(block, PlayerColor(nickname).name(), name.toHtmlEscaped(), time.toHtmlEscaped(),
             message.toHtmlEscaped());
}

QString ChatStatusHtml(const QString& time, const QString& message) {
    QuickRoomBridge::Post({{QStringLiteral("kind"), QStringLiteral("status")},
                           {QStringLiteral("time"), time},
                           {QStringLiteral("text"), message}});
    return QStringLiteral("<p align='center' style='margin-top:10px'><span style='color:#9a9aa8; "
                          "font-size:small'>%1 · %2</span></p>")
        .arg(message.toHtmlEscaped(), time.toHtmlEscaped());
}

} // namespace FritchiiUi
