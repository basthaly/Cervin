// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/game_page.h"

#include <algorithm>
#include <optional>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>

#include "common/game_presets.h"
#include "common/settings.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/quick_settings.h"
#include "yuzu/fritchii/saves_window.h"

namespace FritchiiUi {
namespace {

QPixmap RoundedCover(const QPixmap& source, int size, int radius) {
    const qreal ratio = qApp->devicePixelRatio();
    QPixmap out(QSize(size, size) * ratio);
    out.setDevicePixelRatio(ratio);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
    painter.setClipPath(clip);
    if (source.isNull()) {
        painter.fillRect(QRect(0, 0, size, size), QColor(0x24, 0x23, 0x2c));
    } else {
        painter.drawPixmap(QRect(0, 0, size, size), source);
    }
    return out;
}

/// A card of the settings tab: a title over its rows.
QFrame* Panel(QWidget* parent, const QString& heading, QVBoxLayout** body) {
    auto* panel = new QFrame(parent);
    panel->setObjectName(QStringLiteral("CervinPanel"));
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
    auto* label = new QLabel(heading, panel);
    label->setObjectName(QStringLiteral("CervinPanelHeading"));
    layout->addWidget(label);
    *body = layout;
    return panel;
}

QLabel* Note(QWidget* parent, const QString& text) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("CervinPanelNote"));
    label->setWordWrap(true);
    return label;
}

} // namespace

GamePage::GamePage(QMainWindow* window_, HomeHooks hooks_, std::function<void()> back_)
    : window{window_}, hooks{std::move(hooks_)}, back{std::move(back_)} {
    setObjectName(QStringLiteral("CervinGamePage"));
    setAttribute(Qt::WA_StyledBackground);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(36, 24, 36, 0);
    layout->setSpacing(18);

    auto* back_button = new QPushButton(Icon(QStringLiteral("chevron-left"), 18), tr("Home"), this);
    back_button->setObjectName(QStringLiteral("CervinPageBack"));
    back_button->setCursor(Qt::PointingHandCursor);
    back_button->setFocusPolicy(Qt::NoFocus);
    connect(back_button, &QPushButton::clicked, this, [this] { back(); });
    layout->addWidget(back_button, 0, Qt::AlignLeft);

    scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("CervinHomeScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("CervinHomeContent"));
    auto* column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 0, 36);
    column->setSpacing(22);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    // The game: cover, name, play time, Play.
    auto* hero = new QHBoxLayout;
    hero->setSpacing(28);
    cover = new QLabel(content);
    cover->setFixedSize(180, 180);
    hero->addWidget(cover, 0, Qt::AlignBottom);
    auto* info_column = new QVBoxLayout;
    info_column->setSpacing(10);
    info_column->addStretch(1);
    kicker = new QLabel(content);
    kicker->setObjectName(QStringLiteral("CervinGameKicker"));
    title = new QLabel(content);
    title->setObjectName(QStringLiteral("CervinGameTitle"));
    title->setWordWrap(true);
    meta = new QLabel(content);
    meta->setObjectName(QStringLiteral("CervinHeroMeta"));
    meta->setWordWrap(true);
    info_column->addWidget(kicker);
    info_column->addWidget(title);
    info_column->addWidget(meta);
    info_column->addSpacing(6);
    auto* actions = new QHBoxLayout;
    actions->setSpacing(10);
    auto* play = new QPushButton(Glyph(QStringLiteral("play"), 0x16121f, 18), tr("Play"), content);
    play->setObjectName(QStringLiteral("CervinHeroPlay"));
    play->setIconSize(QSize(18, 18));
    play->setCursor(Qt::PointingHandCursor);
    connect(play, &QPushButton::clicked, this,
            [this] { hooks.play(info.game.path, info.game.program_id); });
    auto* online = new QPushButton(Icon(QStringLiteral("network"), 18), tr("Play online..."),
                                   content);
    online->setObjectName(QStringLiteral("CervinHeroSecondary"));
    online->setCursor(Qt::PointingHandCursor);
    connect(online, &QPushButton::clicked, this, [this] {
        if (auto* const lobby = window->findChild<QAction*>(QStringLiteral("action_View_Lobby"))) {
            lobby->trigger();
        }
    });
    favorite = new QPushButton(content);
    favorite->setObjectName(QStringLiteral("CervinHeroSecondary"));
    favorite->setCursor(Qt::PointingHandCursor);
    connect(favorite, &QPushButton::clicked, this, [this] {
        // The game list's own Favorite entry (the first of its menu) keeps its Favorites folder
        // in step.
        if (!hooks.game_menu) {
            return;
        }
        QMenu menu;
        hooks.game_menu(menu, info.game.program_id, info.game.path.toStdString());
        if (!menu.actions().isEmpty()) {
            menu.actions().first()->trigger();
        }
        QTimer::singleShot(0, this, &GamePage::UpdateFavorite);
    });
    actions->addWidget(play);
    actions->addWidget(online);
    actions->addWidget(favorite);
    actions->addStretch(1);
    info_column->addLayout(actions);
    hero->addLayout(info_column, 1);
    column->addLayout(hero);

    // The tabs.
    auto* tab_row = new QHBoxLayout;
    tab_row->setSpacing(24);
    tabs = new QButtonGroup(this);
    tabs->setExclusive(true);
    const QStringList names{tr("This game's settings"), tr("Updates, DLC and mods"),
                            tr("Files and tools")};
    for (int i = 0; i < names.size(); ++i) {
        auto* button = new QPushButton(names[i], content);
        button->setObjectName(QStringLiteral("CervinGameTab"));
        button->setCheckable(true);
        button->setChecked(i == 0);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        tabs->addButton(button, i);
        tab_row->addWidget(button);
    }
    tab_row->addStretch(1);
    auto* tab_line = new QFrame(content);
    tab_line->setObjectName(QStringLiteral("CervinTabLine"));
    tab_line->setFixedHeight(1);
    auto* tabs_box = new QVBoxLayout;
    tabs_box->setSpacing(0);
    tabs_box->addLayout(tab_row);
    tabs_box->addWidget(tab_line);
    column->addLayout(tabs_box);
    stack = new QStackedWidget(content);
    column->addWidget(stack);
    column->addStretch(1);
    connect(tabs, &QButtonGroup::idClicked, stack, &QStackedWidget::setCurrentIndex);
}

void GamePage::Open(const GamePageInfo& info_) {
    info = info_;
    cover->setPixmap(RoundedCover(info.game.icon, 180, 16));
    kicker->setText(tr("Title ID %1")
                        .arg(QStringLiteral("%1").arg(info.game.program_id, 16, 16,
                                                      QLatin1Char('0')))
                        .toUpper());
    title->setText(info.game.title);
    meta->setText(info.meta);
    UpdateFavorite();
    if (auto* const first = tabs->button(0)) {
        first->setChecked(true);
    }
    Rebuild();
    stack->setCurrentIndex(0);
    scroll->ensureVisible(0, 0);
}

void GamePage::UpdateFavorite() {
    const bool on = UISettings::values.favorited_ids.contains(info.game.program_id);
    favorite->setText(on ? tr("In your favourites") : tr("Add to favourites"));
    favorite->setProperty("cervinOn", on);
    favorite->style()->unpolish(favorite);
    favorite->style()->polish(favorite);
}

void GamePage::Rebuild() {
    while (stack->count() > 0) {
        QWidget* const old = stack->widget(0);
        stack->removeWidget(old);
        old->deleteLater();
    }
    stack->addWidget(MakeSettingsTab());
    stack->addWidget(MakeAddOnsTab());
    stack->addWidget(MakeFilesTab());
    stack->setCurrentIndex(std::max(0, tabs->checkedId()));
}

QWidget* GamePage::MakeSettingsTab() {
    auto* tab = new QWidget;
    auto* row = new QHBoxLayout(tab);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(20);
    auto* cards = new QGridLayout;
    cards->setHorizontalSpacing(16);
    cards->setVerticalSpacing(16);
    row->addLayout(cards, 1);

    const u64 id = info.game.program_id;
    const bool running = hooks.emulation_running();
    const bool editable = !running && static_cast<bool>(hooks.with_game_settings);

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

    std::vector<std::optional<u32>> current(choices.size());
    bool mkw_recommended = true;
    if (editable) {
        hooks.with_game_settings(id, [&] {
            for (size_t i = 0; i < choices.size(); ++i) {
                current[i] = choices[i].read();
            }
            mkw_recommended = Settings::values.mkw_recommended.GetValue();
            return false;
        });
    }

    const auto add_choice = [&](QVBoxLayout* body, size_t i) {
        auto* label = new QLabel(choices[i].label, tab);
        label->setObjectName(QStringLiteral("CervinPanelLabel"));
        body->addWidget(label);
        auto* combo = new QComboBox(tab);
        combo->addItem(tr("As in Settings"));
        for (const auto& [text, value] : choices[i].items) {
            combo->addItem(text, value);
        }
        if (current[i]) {
            const int found = combo->findData(*current[i]);
            combo->setCurrentIndex(found >= 0 ? found : 0);
        }
        combo->setEnabled(editable);
        connect(combo, QOverload<int>::of(&QComboBox::activated), this,
                [this, id, combo, write = choices[i].write](int index) {
                    const std::optional<u32> value =
                        index <= 0 ? std::nullopt
                                   : std::optional<u32>{combo->itemData(index).toUInt()};
                    hooks.with_game_settings(id, [&] {
                        write(value);
                        return true;
                    });
                });
        body->addWidget(combo);
    };

    QVBoxLayout* body = nullptr;
    QFrame* image = Panel(tab, tr("Picture"), &body);
    add_choice(body, 0);
    add_choice(body, 1);
    body->addWidget(Note(tab, tr("DLSS needs an NVIDIA RTX card. \"As in Settings\" follows your "
                                 "main settings.")));
    cards->addWidget(image, 0, 0);

    QFrame* console = Panel(tab, tr("Console"), &body);
    add_choice(body, 2);
    add_choice(body, 3);
    body->addWidget(Note(tab, tr("TV: the best picture. Handheld: lighter for small cards.")));
    cards->addWidget(console, 0, 1);

    QFrame* shaders = Panel(tab, tr("Shaders"), &body);
    body->addWidget(Note(tab, tr("Shaders this game has already used are kept, so effects don't "
                                 "stutter the next time. Clear them only if the picture looks "
                                 "wrong after an update.")));
    auto* clear = new QPushButton(tr("Delete Shader Cache..."), tab);
    clear->setObjectName(QStringLiteral("CervinPanelButton"));
    clear->setCursor(Qt::PointingHandCursor);
    clear->setEnabled(!running);
    connect(clear, &QPushButton::clicked, this, [this, id] { hooks.delete_shader_cache(id); });
    body->addWidget(clear, 0, Qt::AlignLeft);
    cards->addWidget(shaders, 1, 0);
    cards->setColumnStretch(0, 1);
    cards->setColumnStretch(1, 1);
    // The cards keep their own height: the tab is as tall as the tallest one (the files).
    cards->setRowStretch(2, 1);

    auto* aside = new QVBoxLayout;
    aside->setSpacing(16);
    if (running) {
        QFrame* busy = Panel(tab, tr("A game is running"), &body);
        busy->setProperty("cervinAccent", true);
        body->addWidget(Note(tab, tr("Close the game to change them here.")));
        aside->addWidget(busy);
    }
    if (id == Settings::MarioKartWorldProgramId && !mkw_recommended) {
        QFrame* reco = Panel(tab, tr("Recommended settings"), &body);
        reco->setProperty("cervinAccent", true);
        body->addWidget(Note(tab, tr("Cervin has settings made for this game: smoother races, "
                                     "especially online.")));
        auto* apply = new QPushButton(tr("Recommended settings for this game..."), tab);
        apply->setProperty("cervinPrimary", true);
        apply->setCursor(Qt::PointingHandCursor);
        connect(apply, &QPushButton::clicked, this, [this, id] {
            hooks.game_settings(id, info.game.path.toStdString());
            Rebuild();
        });
        body->addWidget(apply, 0, Qt::AlignLeft);
        aside->addWidget(reco);
    }
    QFrame* all = Panel(tab, tr("All the game's settings"), &body);
    body->addWidget(Note(tab, tr("Graphics, audio, controls and more, for this game only. "
                                 "Everything else follows your Settings.")));
    auto* open_all = new QPushButton(tr("Open"), tab);
    open_all->setObjectName(QStringLiteral("CervinPanelButton"));
    open_all->setCursor(Qt::PointingHandCursor);
    connect(open_all, &QPushButton::clicked, this, [this, id] {
        hooks.game_settings(id, info.game.path.toStdString());
        Rebuild();
    });
    body->addWidget(open_all, 0, Qt::AlignLeft);
    aside->addWidget(all);
    aside->addStretch(1);
    auto* aside_box = new QWidget(tab);
    aside_box->setFixedWidth(340);
    aside_box->setLayout(aside);
    row->addWidget(aside_box, 0, Qt::AlignTop);
    return tab;
}

QWidget* GamePage::MakeAddOnsTab() {
    auto* tab = new QWidget;
    auto* column = new QVBoxLayout(tab);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(10);
    QStringList lines;
    for (const QString& line : info.game.addons.split(QChar(10))) {
        if (!line.trimmed().isEmpty()) {
            lines.append(line.trimmed());
        }
    }
    if (lines.isEmpty()) {
        column->addWidget(Note(tab, tr("No update, DLC or mod installed for this game.")));
    }
    for (const QString& line : lines) {
        auto* row = new QFrame(tab);
        row->setObjectName(QStringLiteral("CervinRow"));
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(16, 12, 16, 12);
        auto* icon = new QLabel(row);
        icon->setPixmap(Icon(QStringLiteral("plus"), 18).pixmap(18));
        auto* text = new QLabel(line, row);
        text->setObjectName(QStringLiteral("CervinRowText"));
        row_layout->addWidget(icon);
        row_layout->addWidget(text, 1);
        column->addWidget(row);
    }
    column->addWidget(Note(tab, tr("To add an update or a DLC, use File > Install Files. Mods go "
                                   "in the mod folder (Files and tools > Open Mod Data "
                                   "Location).")));
    column->addStretch(1);
    return tab;
}

QWidget* GamePage::MakeFilesTab() {
    auto* tab = new QWidget;
    auto* column = new QVBoxLayout(tab);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(14);

    auto* saves = new QPushButton(Icon(QStringLiteral("list"), 17), tr("Manage saves..."), tab);
    saves->setObjectName(QStringLiteral("CervinPanelButton"));
    saves->setCursor(Qt::PointingHandCursor);
    connect(saves, &QPushButton::clicked, this,
            [this] { ShowSavesWindow(window, hooks.emulation_running); });
    column->addWidget(saves, 0, Qt::AlignLeft);

    if (!hooks.game_menu) {
        column->addStretch(1);
        return tab;
    }
    // The game list's right-click entries, as buttons: the menu stays alive with the tab.
    auto* menu = new QMenu(tab);
    hooks.game_menu(*menu, info.game.program_id, info.game.path.toStdString());
    QList<QAction*> entries = menu->actions();
    // Favorite and Start Game are on the page itself (its first entry and the one after the
    // first separator).
    if (entries.size() > 4 && entries[1]->isSeparator() && entries[4]->isSeparator()) {
        entries.removeAt(2);
        entries.removeAt(0);
    }
    const auto add_group = [&](const QString& heading, const QList<QAction*>& actions) {
        QList<QAction*> shown;
        for (QAction* const action : actions) {
            if (!action->isSeparator() && action->menu() == nullptr && action->isVisible()) {
                shown.append(action);
            }
        }
        if (shown.isEmpty()) {
            return;
        }
        auto* label = new QLabel(heading, tab);
        label->setObjectName(QStringLiteral("CervinPanelHeading"));
        column->addWidget(label);
        auto* grid = new QGridLayout;
        grid->setHorizontalSpacing(10);
        grid->setVerticalSpacing(10);
        for (int i = 0; i < shown.size(); ++i) {
            QAction* const action = shown[i];
            auto* button = new QPushButton(action->text().remove(QLatin1Char('&')), tab);
            button->setObjectName(QStringLiteral("CervinActionButton"));
            button->setCursor(Qt::PointingHandCursor);
            button->setEnabled(action->isEnabled());
            connect(button, &QPushButton::clicked, action, &QAction::trigger);
            grid->addWidget(button, i / 2, i % 2);
        }
        grid->setColumnStretch(0, 1);
        grid->setColumnStretch(1, 1);
        column->addLayout(grid);
    };
    add_group(tr("Files"), entries);
    for (QAction* const entry : entries) {
        if (QMenu* const sub = entry->menu()) {
            add_group(sub->title().remove(QLatin1Char('&')), sub->actions());
        }
    }
    column->addStretch(1);
    return tab;
}

} // namespace FritchiiUi
