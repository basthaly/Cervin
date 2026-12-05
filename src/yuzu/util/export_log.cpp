// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/util/export_log.h"
#include "yuzu/util/profiling_mode.h"

#include <algorithm>
#include <thread>
#include <utility>

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDrag>
#include <QFileIconProvider>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMap>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>
#include <quazip.h>
#include <quazipfile.h>
#include <quazipnewinfo.h>
#include <zlib.h>

#include "common/cpu_features.h"
#include "common/frizti_settings.h"
#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/memory_detect.h"
#include "common/scm_rev.h"
#include "common/build_stamp.h"
#include "common/settings.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/qt_common.h"
#include "qt_common/util/vk.h"

namespace ExportLog {
namespace {

// A log can reach 100 MiB (1 GiB with extended logging). Past this size the zip keeps the start
// (boot, PC and settings) and the end (where the problem usually is) and cuts the middle.
constexpr qint64 MaxLogBytes = 64LL * 1024 * 1024;
constexpr qint64 HeadBytes = 8LL * 1024 * 1024;

/// Replaces the Windows user name and the PC name wherever they show up as a whole word, so
/// "C:\Users\Name\AppData" becomes "C:\Users\user\AppData" but a word that merely contains the
/// name (a user called "Frizt" and the build name "Frizti") stays as it is.
class Scrubber {
public:
    Scrubber() {
        const auto env = QProcessEnvironment::systemEnvironment();
        Add(env.value(QStringLiteral("USERNAME")), QStringLiteral("user"));
        Add(QDir(QDir::homePath()).dirName(), QStringLiteral("user"));
        Add(env.value(QStringLiteral("COMPUTERNAME")), QStringLiteral("PC"));
        Add(QSysInfo::machineHostName(), QStringLiteral("PC"));
    }

    QString Apply(QString text) const {
        for (const auto& [pattern, replacement] : rules) {
            text.replace(pattern, replacement);
        }
        return text;
    }

private:
    void Add(const QString& word, const QString& replacement) {
        // A one-letter name would garble the whole log.
        if (word.size() < 2) {
            return;
        }
        for (const auto& [pattern, existing] : rules) {
            if (pattern.match(word).hasMatch()) {
                return;
            }
        }
        rules.emplace_back(QRegularExpression(QStringLiteral("(?<![A-Za-z0-9])%1(?![A-Za-z0-9])")
                                                  .arg(QRegularExpression::escape(word)),
                                              QRegularExpression::CaseInsensitiveOption),
                           replacement);
    }

    std::vector<std::pair<QRegularExpression, QString>> rules;
};

QString ReadLog(const QString& path, qint64* size_out) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const qint64 size = file.size();
    *size_out = size;
    QByteArray bytes;
    if (size <= MaxLogBytes) {
        bytes = file.readAll();
    } else {
        bytes = file.read(HeadBytes);
        bytes += QStringLiteral("\n\n[... %1 MB cut from the middle of this log to keep the zip "
                                "small ...]\n\n")
                     .arg((size - MaxLogBytes) / (1024 * 1024))
                     .toUtf8();
        file.seek(size - (MaxLogBytes - HeadBytes));
        bytes += file.readAll();
    }
    return QString::fromUtf8(bytes);
}

QString Line(const QString& name, const QString& value) {
    return QStringLiteral("%1: %2\n").arg(name, value);
}

QString Gigabytes(u64 bytes) {
    return QStringLiteral("%1 GB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0,
                                      'f', 1);
}

/// The card the last game of these logs ran on: the renderer's "Device: <name>" line, newest
/// log first. Empty when no game started in them.
QString LastUsedGpu(const QStringList& logs) {
    static const QRegularExpression device_line(
        QStringLiteral("renderer_vulkan\\.cpp:\\d+:Report: Device: ([^\\r\\n]+)"));
    for (const QString& log : logs) {
        QString last;
        auto matches = device_line.globalMatch(log);
        while (matches.hasNext()) {
            last = matches.next().captured(1).trimmed();
        }
        if (!last.isEmpty()) {
            return last;
        }
    }
    return {};
}

/// OoT's own vulkan_device (Configure Game), or -1 when it uses the global one.
int GameGpuIndex(const QString& game_ini_path, QString* game_name) {
    QFile file(game_ini_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return -1;
    }
    bool own = false;
    int index = -1;
    QString section;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2);
            continue;
        }
        if (section != QStringLiteral("Renderer")) {
            continue;
        }
        if (line == QStringLiteral("vulkan_device\\use_global=false")) {
            own = true;
        } else if (line.startsWith(QStringLiteral("vulkan_device="))) {
            index = line.mid(14).toInt();
        } else if (line.startsWith(QStringLiteral("vulkan_device_name="))) {
            *game_name = line.mid(19);
            if (game_name->size() >= 2 && game_name->startsWith(QLatin1Char('"')) &&
                game_name->endsWith(QLatin1Char('"'))) {
                *game_name = game_name->mid(1, game_name->size() - 2);
            }
        }
    }
    return own ? index : -1;
}

QString SystemSummary(const std::vector<VkDeviceInfo::Record>& vk_device_records,
                      const QStringList& included, const QStringList& logs) {
    QString text;
    text += QStringLiteral("Cervin log export, made %1\n\n")
                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));

    text += QStringLiteral("== Cervin ==\n");
    text += Line(QStringLiteral("Version"), QString::fromStdString(QtCommon::BuildVersionString()));
    text += Line(QStringLiteral("Build"), QStringLiteral("%1, %2, %3")
                                              .arg(QString::fromUtf8(Common::g_build_fullname),
                                                   QString::fromUtf8(Common::g_build_date),
                                                   QString::fromUtf8(Common::g_compiler_id)));
    if (const auto stamp = Common::BuildStamp(); !stamp.empty()) {
        text += Line(QStringLiteral("Build hash"), QString::fromStdString(stamp));
    }
    if (const auto& tag = Common::BuildTag(); !tag.empty()) {
        text += Line(QStringLiteral("Build tag"), QString::fromStdString(tag));
    }
    text += Line(QStringLiteral("Tuned settings revision"),
                 QStringLiteral("%1 (applied: %2)")
                     .arg(Settings::Frizti::Revision)
                     .arg(Settings::values.frizti_settings_revision.GetValue()));
    // A portable copy keeps its data in a "user" folder next to the exe.
    auto data_dir = Common::FS::GetEdenPath(Common::FS::EdenPath::EdenDir);
    if (!data_dir.has_filename()) {
        data_dir = data_dir.parent_path();
    }
    text += Line(QStringLiteral("Portable"),
                 data_dir.filename() == "user" ? QStringLiteral("yes") : QStringLiteral("no"));
    // Help > Profiling Mode: on in this start (with the switches it added), and the saved
    // setting when the next start differs.
    QString profiling = ProfilingMode::Active() ? QStringLiteral("on") : QStringLiteral("off");
    if (ProfilingMode::Active() && !ProfilingMode::Applied().empty()) {
        profiling += QStringLiteral(" (%1)").arg(QString::fromStdString(ProfilingMode::Applied()));
    }
    if (UISettings::values.profiling_mode.GetValue() != ProfilingMode::Active()) {
        profiling += UISettings::values.profiling_mode.GetValue()
                         ? QStringLiteral(", on from the next start")
                         : QStringLiteral(", off from the next start");
    }
    text += Line(QStringLiteral("Profiling mode"), profiling);

    text += QStringLiteral("\n== PC ==\n");
    text += Line(QStringLiteral("OS"), QtCommon::PrettyProductName());
#ifdef ARCHITECTURE_x86_64
    const auto& caps = Common::g_cpu_caps;
    QString cpu = QString::fromUtf8(caps.cpu_string).trimmed();
    cpu += caps.avx512f ? QStringLiteral(" | AVX-512")
           : caps.avx2  ? QStringLiteral(" | AVX2")
           : caps.avx   ? QStringLiteral(" | AVX")
                        : QString{};
    text += Line(QStringLiteral("CPU"), cpu);
#endif
    const auto cores = Common::GetProcessorCount();
    text += Line(QStringLiteral("CPU cores / threads"),
                 QStringLiteral("%1 / %2")
                     .arg(cores ? QString::number(*cores) : QStringLiteral("?"))
                     .arg(std::thread::hardware_concurrency()));
    const auto& memory = Common::GetMemInfo();
    text += Line(QStringLiteral("RAM"), QStringLiteral("%1 (page file %2)")
                                            .arg(Gigabytes(memory.TotalPhysicalMemory),
                                                 Gigabytes(memory.TotalSwapMemory)));
    // "GPU (used)" is the card the last game in these logs ran on (OoT's game settings can pick
    // another one than the global setting: an Arc B580 PC showed its iGPU here, 2026-11-16).
    // The global and game picks are marked; without a game in the logs, the global pick is used.
    const size_t global_gpu = VkDeviceInfo::PickedIndex(
        vk_device_records, Settings::values.vulkan_device.GetValue(true),
        Settings::values.vulkan_device_name.GetValue(true));
    QString game_gpu_name;
    const int game_gpu_index = GameGpuIndex(
        QString::fromStdString(Common::FS::PathToUTF8String(
            Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "custom" /
            "0400486024DEC000.ini")),
        &game_gpu_name);
    const size_t game_gpu =
        game_gpu_index < 0
            ? vk_device_records.size()
            : VkDeviceInfo::PickedIndex(vk_device_records, static_cast<u32>(game_gpu_index),
                                        game_gpu_name.toStdString());
    const QString last_used = LastUsedGpu(logs);
    size_t used_gpu = global_gpu;
    for (size_t i = 0; i < vk_device_records.size(); ++i) {
        if (!last_used.isEmpty() &&
            QString::fromStdString(vk_device_records[i].device_name) == last_used) {
            used_gpu = i;
            break;
        }
    }
    for (size_t i = 0; i < vk_device_records.size(); ++i) {
        const auto& record = vk_device_records[i];
        QString gpu = QString::fromStdString(record.name);
        if (!record.driver_version.empty()) {
            gpu += QStringLiteral(", driver %1").arg(QString::fromStdString(record.driver_version));
        }
        QStringList marks;
        if (i == used_gpu) {
            marks << (last_used.isEmpty() ? QStringLiteral("no game in these logs")
                                          : QStringLiteral("the last game ran on it"));
        }
        if (i == global_gpu) {
            marks << QStringLiteral("global setting");
        }
        if (i == game_gpu) {
            marks << QStringLiteral("OoT game setting");
        }
        if (!marks.isEmpty()) {
            gpu += QStringLiteral(" [%1]").arg(marks.join(QStringLiteral(", ")));
        }
        text += Line(i == used_gpu ? QStringLiteral("GPU (used)") : QStringLiteral("GPU"), gpu);
    }
    if (!last_used.isEmpty() && std::none_of(vk_device_records.begin(), vk_device_records.end(),
                                             [&](const auto& record) {
                                                 return QString::fromStdString(
                                                            record.device_name) == last_used;
                                             })) {
        text += Line(QStringLiteral("GPU (the last game ran on)"), last_used);
    }
    if (vk_device_records.empty()) {
        text += Line(QStringLiteral("GPU"), QStringLiteral("no Vulkan device found"));
    }
    const auto screens = QGuiApplication::screens();
    for (const QScreen* screen : screens) {
        const QSize pixels = screen->size() * screen->devicePixelRatio();
        text += Line(screen == QGuiApplication::primaryScreen() ? QStringLiteral("Screen (main)")
                                                                : QStringLiteral("Screen"),
                     QStringLiteral("%1x%2 at %3 Hz, scale %4%")
                         .arg(pixels.width())
                         .arg(pixels.height())
                         .arg(screen->refreshRate(), 0, 'f', 0)
                         .arg(qRound(screen->devicePixelRatio() * 100)));
    }

    text += QStringLiteral("\n== Settings that matter for support ==\n");
    auto& values = Settings::values;
    std::vector<Settings::BasicSetting*> settings{
        &values.renderer_backend, &values.vulkan_device,   &values.oot_30fps,
        &values.use_speed_limit,  &values.speed_limit,     &values.accelerate_astc,
        &values.astc_recompression, &values.oot_high_refresh, &values.oot_high_refresh_cap,
    };
    for (auto* setting : Settings::Frizti::TunedSettings(values)) {
        settings.push_back(setting);
    }
    for (const auto* setting : settings) {
        text += Line(QString::fromStdString(setting->GetLabel()),
                     QString::fromStdString(setting->Canonicalize()));
    }

    // Ocarina's game-specific settings (right-click > Configure Game, a value with a clear button):
    // they beat the global ones, the usual reason "my settings didn't apply" (2026-11-09).
    text += QStringLiteral("\n== OoT game-specific settings (these beat the global ones) ==\n");
    {
        const auto game_ini = Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "custom" /
                              "0400486024DEC000.ini";
        QFile file(QString::fromStdString(Common::FS::PathToUTF8String(game_ini)));
        QStringList overridden;
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString section;
            QSet<QString> own;
            QMap<QString, QString> values_by_key;
            while (!file.atEnd()) {
                const QString line = QString::fromUtf8(file.readLine()).trimmed();
                if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
                    section = line.mid(1, line.size() - 2);
                    continue;
                }
                const qsizetype eq = line.indexOf(QLatin1Char('='));
                if (eq <= 0) {
                    continue;
                }
                const QString key = line.left(eq);
                const QString value = line.mid(eq + 1);
                if (key.endsWith(QStringLiteral("\\use_global"))) {
                    if (value == QStringLiteral("false")) {
                        own.insert(section + QLatin1Char('/') + key.chopped(11));
                    }
                } else if (!key.contains(QLatin1Char('\\'))) {
                    values_by_key.insert(section + QLatin1Char('/') + key, value);
                }
            }
            for (const QString& key : own) {
                overridden << QStringLiteral("%1: %2").arg(key, values_by_key.value(key));
            }
            overridden.sort();
        }
        text += overridden.isEmpty() ? QStringLiteral("none") : overridden.join(QLatin1Char('\n'));
        text += QLatin1Char('\n');
    }

    QStringList switches;
    const auto env = QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys()) {
        if (key.startsWith(QStringLiteral("EDEN_")) || key.startsWith(QStringLiteral("LICHII_"))) {
            switches << QStringLiteral("%1=%2").arg(key, env.value(key));
        }
    }
    switches.sort();
    text += QStringLiteral("\n== Switches (environment) ==\n");
    text += switches.isEmpty() ? QStringLiteral("none") : switches.join(QLatin1Char('\n'));
    text += QLatin1Char('\n');

    text += QStringLiteral("\n== In this zip ==\n");
    text += included.join(QLatin1Char('\n'));
    text += QLatin1Char('\n');
    text += QStringLiteral("\nThe Windows user name and PC name were replaced with \"user\" and "
                           "\"PC\" everywhere in this zip.\n");
    return text;
}

bool AddFile(QuaZip& zip, const QString& name, const QByteArray& data) {
    QuaZipFile out(&zip);
    if (!out.open(QIODevice::WriteOnly, QuaZipNewInfo(name), nullptr, 0, Z_DEFLATED,
                  Z_DEFAULT_COMPRESSION)) {
        return false;
    }
    const bool written = out.write(data) == data.size();
    out.close();
    return written && out.getZipError() == ZIP_OK;
}

void ShowInExplorer(const QString& path) {
#ifdef _WIN32
    if (QProcess::startDetached(QStringLiteral("explorer.exe"),
                                {QStringLiteral("/select,"), QDir::toNativeSeparators(path)})) {
        return;
    }
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

// Cervin (owner 2026-12-05: sending many logs, the save dialog, the message box and the Explorer
// window every time were a pain): the folder is chosen once and kept in export-log.ini next to
// the config; each export goes straight there, and a small window shows the zip as a tile to
// drag into Discord or any other program (or copy), without opening Explorer.
QString FolderSettingsPath() {
    return QDir(QString::fromStdString(Common::FS::PathToUTF8String(
                    Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir))))
        .filePath(QStringLiteral("export-log.ini"));
}

QString SavedFolder() {
    const QSettings settings(FolderSettingsPath(), QSettings::IniFormat);
    const QString folder = settings.value(QStringLiteral("folder")).toString();
    return !folder.isEmpty() && QDir(folder).exists() ? folder : QString{};
}

/// Asks for the logs' folder (starting at the saved one, else Downloads) and keeps it. Empty if
/// the player cancelled.
QString AskFolder(QWidget* parent) {
    QString start = SavedFolder();
    if (start.isEmpty()) {
        start = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    }
    const QString folder = QFileDialog::getExistingDirectory(
        parent, QObject::tr("Choose the folder for your logs"), start);
    if (folder.isEmpty()) {
        return {};
    }
    QSettings settings(FolderSettingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("folder"), folder);
    settings.sync();
    return folder;
}

/// Cervin-log-<date>-<time>.zip in `folder`; with the seconds if that name is taken already.
QString NewZipPath(const QString& folder) {
    const QDateTime now = QDateTime::currentDateTime();
    QString path = QDir(folder).filePath(
        QStringLiteral("Cervin-log-%1.zip").arg(now.toString(QStringLiteral("yyyy-MM-dd-HHmm"))));
    for (int n = 2; QFileInfo::exists(path); ++n) {
        path = QDir(folder).filePath(
            QStringLiteral("Cervin-log-%1%2.zip")
                .arg(now.toString(QStringLiteral("yyyy-MM-dd-HHmmss")),
                     n == 2 ? QString{} : QStringLiteral("-%1").arg(n)));
    }
    return path;
}

QMimeData* FileMime(const QString& path) {
    auto* mime = new QMimeData;
    mime->setUrls({QUrl::fromLocalFile(path)});
    return mime;
}

/// The exported zip as a tile: drag it out of Cervin into Discord, a browser or Explorer.
class FileTile : public QFrame {
public:
    explicit FileTile(QWidget* parent) : QFrame(parent) {
        setObjectName(QStringLiteral("exportLogTile"));
        setFrameShape(QFrame::StyledPanel);
        setCursor(Qt::OpenHandCursor);
        setToolTip(QObject::tr("Drag this file into Discord or any other program"));
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(12, 10, 12, 10);
        layout->setSpacing(12);
        icon_label = new QLabel(this);
        layout->addWidget(icon_label);
        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        name_label = new QLabel(this);
        QFont bold = name_label->font();
        bold.setBold(true);
        name_label->setFont(bold);
        folder_label = new QLabel(this);
        folder_label->setStyleSheet(QStringLiteral("color: palette(mid);"));
        text->addWidget(name_label);
        text->addWidget(folder_label);
        layout->addLayout(text, 1);
    }

    void SetPath(const QString& new_path) {
        path = new_path;
        const QFileInfo info(path);
        icon_label->setPixmap(QFileIconProvider().icon(info).pixmap(32, 32));
        name_label->setText(info.fileName());
        folder_label->setText(QDir::toNativeSeparators(info.absolutePath()));
    }

    const QString& Path() const {
        return path;
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            press = event->position().toPoint();
            pressed = true;
        }
        QFrame::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        pressed = false;
        QFrame::mouseReleaseEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (!pressed || (event->position().toPoint() - press).manhattanLength() <
                            QApplication::startDragDistance()) {
            QFrame::mouseMoveEvent(event);
            return;
        }
        pressed = false;
        auto* drag = new QDrag(this);
        drag->setMimeData(FileMime(path));
        drag->setPixmap(QFileIconProvider().icon(QFileInfo(path)).pixmap(32, 32));
        drag->exec(Qt::CopyAction);
    }

private:
    QString path;
    QLabel* icon_label{};
    QLabel* name_label{};
    QLabel* folder_label{};
    QPoint press;
    bool pressed{};
};

/// Moves `path` into `folder` (a copy and a delete across drives). The new path, or `path` if
/// it could not move.
QString MoveInto(const QString& path, const QString& folder) {
    const QString target = NewZipPath(folder);
    if (QFile::rename(path, target)) {
        return target;
    }
    if (QFile::copy(path, target)) {
        QFile::remove(path);
        return target;
    }
    return path;
}

/// Not modal: the main window stays usable, and the window can stay open to drag from.
void ShowExported(QWidget* parent, const QString& path) {
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QObject::tr("Log Exported"));
    dialog->setMinimumWidth(460);
    auto* layout = new QVBoxLayout(dialog);
    auto* hint = new QLabel(QObject::tr("Drag the file into your message, or copy it and paste "
                                        "it there."),
                            dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* tile = new FileTile(dialog);
    tile->SetPath(path);
    layout->addWidget(tile);
    auto* note = new QLabel(QObject::tr("Your Windows user name and PC name are removed from it."),
                            dialog);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: palette(mid);"));
    layout->addWidget(note);

    auto* buttons = new QHBoxLayout;
    auto* copy = new QPushButton(QObject::tr("Copy"), dialog);
    auto* open = new QPushButton(QObject::tr("Show in folder"), dialog);
    auto* change = new QPushButton(QObject::tr("Change folder..."), dialog);
    auto* close = new QPushButton(QObject::tr("Close"), dialog);
    buttons->addWidget(copy);
    buttons->addWidget(open);
    buttons->addWidget(change);
    buttons->addStretch(1);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    QObject::connect(copy, &QPushButton::clicked, dialog, [tile, copy] {
        QApplication::clipboard()->setMimeData(FileMime(tile->Path()));
        copy->setText(QObject::tr("Copied"));
    });
    QObject::connect(open, &QPushButton::clicked, dialog,
                     [tile] { ShowInExplorer(tile->Path()); });
    QObject::connect(change, &QPushButton::clicked, dialog, [dialog, tile, copy] {
        const QString folder = AskFolder(dialog);
        if (folder.isEmpty() ||
            QDir(folder) == QDir(QFileInfo(tile->Path()).absolutePath())) {
            return;
        }
        tile->SetPath(MoveInto(tile->Path(), folder));
        copy->setText(QObject::tr("Copy"));
    });
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    close->setDefault(true);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

} // namespace

void Export(QWidget* parent, const std::vector<VkDeviceInfo::Record>& vk_device_records) {
    // The folder is asked only the first time (or when the saved one is gone).
    QString folder = SavedFolder();
    if (folder.isEmpty()) {
        folder = AskFolder(parent);
        if (folder.isEmpty()) {
            return;
        }
    }
    const QString path = NewZipPath(folder);

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // Logging writes through a buffer: flush it so the zip has everything up to now.
    Common::Log::Stop();

    const QString log_dir = QString::fromStdString(
        Common::FS::PathToUTF8String(Common::FS::GetEdenPath(Common::FS::EdenPath::LogDir)));
    const QString usual_path = QDir(log_dir).filePath(QStringLiteral(LOG_FILE));
    const QString previous_path = usual_path + QStringLiteral(".old.txt");
    // The file this session really writes: another Fritchii that never finished closing keeps
    // the usual one locked, and that one then holds the stuck process's old log.
    bool usual_locked = false;
    const auto session_file = Common::Log::FilePath(&usual_locked);
    const QString current_path =
        session_file.empty()
            ? usual_path
            : QString::fromStdString(Common::FS::PathToUTF8String(session_file));

    const Scrubber scrubber;
    QStringList included;
    QStringList logs; ///< Newest first, for the GPU the last game ran on
    std::vector<std::pair<QString, QByteArray>> files;
    const auto add_log = [&](const QString& source, const QString& name, const QString& what) {
        qint64 size = 0;
        const QString text = ReadLog(source, &size);
        if (size == 0) {
            return;
        }
        logs << text;
        files.emplace_back(name, scrubber.Apply(text).toUtf8());
        included << QStringLiteral("%1: %2 (%3 KB)").arg(name, what).arg((size + 1023) / 1024);
    };
    add_log(current_path, QStringLiteral("log-this-session.txt"),
            QObject::tr("the log of this session"));
    if (usual_locked) {
        add_log(usual_path, QStringLiteral("log-stuck-process.txt"),
                QObject::tr("the log of a Cervin that was still running when this one started"));
        included << QStringLiteral(
            "WARNING: another Cervin was still running when this session started. End it in "
            "Task Manager (or restart the PC), then start Cervin again.");
    } else {
        add_log(previous_path, QStringLiteral("log-previous-session.txt"),
                QObject::tr("the log of the session before"));
    }
    included.prepend(QStringLiteral("system-info.txt: this summary"));
    files.emplace(files.begin(), QStringLiteral("system-info.txt"),
                  scrubber.Apply(SystemSummary(vk_device_records, included, logs)).toUtf8());

    bool ok = false;
    {
        QuaZip zip(path);
        if (zip.open(QuaZip::mdCreate)) {
            ok = true;
            for (const auto& [name, data] : files) {
                ok = ok && AddFile(zip, name, data);
            }
            zip.close();
            ok = ok && zip.getZipError() == ZIP_OK;
        }
    }

    QApplication::restoreOverrideCursor();

    if (!ok) {
        QFile::remove(path);
        QMessageBox::warning(parent, QObject::tr("Export Log"),
                             QObject::tr("Couldn't save the log to %1.\nTry another folder.")
                                 .arg(QDir::toNativeSeparators(path)));
        // The next export asks for a folder again.
        QSettings(FolderSettingsPath(), QSettings::IniFormat).remove(QStringLiteral("folder"));
        return;
    }

    ShowExported(parent, path);
}

} // namespace ExportLog
