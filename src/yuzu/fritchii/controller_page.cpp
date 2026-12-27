// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/controller_page.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QQuickWidget>
#include <QScrollArea>
#include <QStackedLayout>
#include <QTimer>

#include <cstdlib>

#include "common/logging.h"
#include "common/settings.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "yuzu/configuration/configure_input_player.h"
#include "yuzu/configuration/input_profiles.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/quick_controller.h"

namespace FritchiiUi {

ControllerPage::ControllerPage(QWidget* parent, int player_,
                               InputCommon::InputSubsystem* input_subsystem,
                               Core::HID::HIDCore& hid_core_, bool powered_on,
                               std::function<void()> save_, std::function<void()> close_)
    : QWidget(parent), player{player_}, hid_core{hid_core_}, profiles{std::make_unique<InputProfiles>()},
      save{std::move(save_)}, close{std::move(close_)} {
    setObjectName(QStringLiteral("CervinControllerPage"));
    setAttribute(Qt::WA_StyledBackground);

    page = new ConfigureInputPlayer(nullptr, static_cast<std::size_t>(player), nullptr,
                                    input_subsystem, profiles.get(), hid_core, powered_on);
    connect(page, &ConfigureInputPlayer::Connected, page, &ConfigureInputPlayer::ConnectPlayer);
    connect(page, &ConfigureInputPlayer::RefreshInputDevices, page,
            &ConfigureInputPlayer::UpdateInputDeviceCombobox);
    connect(page, &ConfigureInputPlayer::RefreshInputProfiles, page,
            &ConfigureInputPlayer::UpdateInputProfiles, Qt::QueuedConnection);

    // The page in Qt Quick (owner 2026-12-06), over the classic one that stays the source of
    // truth: visible but covered, so it can grab the keyboard and mouse while a button waits
    // for an input. Its live preview is lifted above the view.
    if (!std::getenv("CERVIN_CLASSIC_CONTROLLER_PAGE")) {
        auto* const bridge = new QuickControllerBridge(
            this, page, player,
            {.save = [this] { Save(); },
             .cancel = [this] { close(); }});
        if (QQuickWidget* const view = bridge->MakeView(this)) {
            auto* const stack = new QStackedLayout(this);
            stack->setStackingMode(QStackedLayout::StackAll);
            stack->addWidget(page);
            stack->addWidget(view);
            stack->setCurrentWidget(view);
            view->raise();
            if (auto* const preview = page->findChild<QWidget*>(QStringLiteral("controllerFrame"))) {
                preview->setParent(this);
                preview->hide();
                bridge->SetPreview(preview);
            }
            return;
        }
        delete bridge;
    }

    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(28, 20, 28, 20);
    column->setSpacing(14);

    // Back, the player, Connected.
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("CervinPageHeader"));
    auto* row = new QHBoxLayout(header);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(16);
    auto* back = new QPushButton(Icon(QStringLiteral("chevron-left"), 18), tr("Settings"), header);
    back->setObjectName(QStringLiteral("CervinPageBack"));
    back->setCursor(Qt::PointingHandCursor);
    connect(back, &QPushButton::clicked, this, [this] {
        QTimer::singleShot(0, this, [this] { close(); });
    });
    row->addWidget(back);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    auto* title = new QLabel(tr("Player %1").arg(player + 1), header);
    title->setObjectName(QStringLiteral("CervinPageTitle"));
    auto* subtitle = new QLabel(
        tr("Choose the controller, then click a button below and press the one you want."), header);
    subtitle->setObjectName(QStringLiteral("CervinPageSubtitle"));
    titles->addWidget(title);
    titles->addWidget(subtitle);
    row->addLayout(titles, 1);
    column->addWidget(header);

    // The classic player page, scrolled when the window is small. Its own "Connect Controller"
    // box only reports a click (the classic Controls page connected the player); here it
    // connects the player itself, so there is one box, not two (owner 2026-11-30 screenshot).
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("CervinControllerScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(page);
    column->addWidget(scroll, 1);

    // Defaults and Clear on the left, Cancel and Save on the right.
    auto* bottom = new QHBoxLayout;
    bottom->setSpacing(10);
    auto* defaults = new QPushButton(tr("Defaults"), this);
    connect(defaults, &QPushButton::clicked, page, &ConfigureInputPlayer::RestoreDefaults);
    auto* clear = new QPushButton(tr("Clear all"), this);
    connect(clear, &QPushButton::clicked, page, &ConfigureInputPlayer::ClearAll);
    auto* cancel = new QPushButton(tr("Cancel"), this);
    connect(cancel, &QPushButton::clicked, this, [this] {
        QTimer::singleShot(0, this, [this] { close(); });
    });
    auto* ok = new QPushButton(tr("Save"), this);
    ok->setProperty("cervinPrimary", true);
    connect(ok, &QPushButton::clicked, this, [this] { QTimer::singleShot(0, this, &ControllerPage::Save); });
    for (QPushButton* const button : {defaults, clear, cancel, ok}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(38);
        button->setAutoDefault(false);
    }
    bottom->addWidget(defaults);
    bottom->addWidget(clear);
    bottom->addStretch(1);
    bottom->addWidget(cancel);
    bottom->addWidget(ok);
    column->addLayout(bottom);
}

ControllerPage::~ControllerPage() {
    if (saved) {
        return;
    }
    // Every change acts on the controller at once: closed without saving, it goes back to what
    // it was. A game that starts reads its controllers again, a running one does not.
    if (player == 0) {
        hid_core.GetEmulatedController(Core::HID::NpadIdType::Player1)->RestoreConfig();
        hid_core.GetEmulatedController(Core::HID::NpadIdType::Handheld)->RestoreConfig();
    } else {
        hid_core.GetEmulatedControllerByIndex(static_cast<std::size_t>(player))->RestoreConfig();
    }
}

void ControllerPage::Save() {
    // As the classic Controls page: the player's buttons into the global settings, written.
    const bool was_global = Settings::values.players.UsingGlobal();
    Settings::values.players.SetGlobal(true);
    page->ApplyConfiguration();
    Settings::values.players.SetGlobal(was_global);
    saved = true;
    LOG_INFO(Frontend, "Settings: player {} controls saved", player + 1);
    if (save) {
        save();
    }
    close();
}

} // namespace FritchiiUi
