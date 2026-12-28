// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/home_photos.h"

#include <algorithm>
#include <array>
#include <utility>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSaveFile>

#include "common/fs/path_util.h"
#include "common/logging.h"

#ifdef _WIN32
#include <objbase.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#endif

namespace FritchiiUi {
namespace {

#ifdef _WIN32
/// What Qt has no reader for here (WebP, most pictures saved from the web; HEIC, AVIF): Windows'
/// own decoders.
QImage ReadWithWindows(const QByteArray& bytes) {
    using Microsoft::WRL::ComPtr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    QImage image;
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapSource> source;
        UINT width = 0;
        UINT height = 0;
        stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.constData()),
                                        static_cast<UINT>(bytes.size())));
        if (stream &&
            SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->CreateDecoderFromStream(
                stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) &&
            SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, frame.Get(),
                                             &source)) &&
            SUCCEEDED(source->GetSize(&width, &height)) && width > 0 && height > 0 &&
            u64{width} * height <= 100'000'000) {
            image = QImage(static_cast<int>(width), static_cast<int>(height),
                           QImage::Format_ARGB32);
            if (image.isNull() ||
                FAILED(source->CopyPixels(nullptr, static_cast<UINT>(image.bytesPerLine()),
                                          static_cast<UINT>(image.sizeInBytes()), image.bits()))) {
                image = {};
            }
        }
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return image;
}
#endif

constexpr int PhotoWidth = 2560;
constexpr qint64 MaxPhotoBytes = 64 * 1024 * 1024;

/// Sky top and bottom, sunlit and shaded faces, far and near ridges, stars.
struct Palette {
    const char* sky_top;
    const char* sky_low;
    const char* light;
    const char* shade;
    const char* far_ridge;
    const char* near_ridge;
    bool stars;
};

constexpr std::array<Palette, PeakPalettes> Palettes{{
    {"#2f6fae", "#f3cfa0", "#fff1dc", "#5f7ea6", "#7f94b4", "#33496b", false}, // day
    {"#0f4a4c", "#e9c67c", "#f8e2a9", "#35686a", "#3b7a70", "#123c3b", false}, // forest
    {"#5b3a6e", "#f2a58c", "#ffd9c4", "#8a5476", "#a4667f", "#4a2c4c", false}, // dusk
    {"#0b1630", "#3d5f8f", "#c9dcf2", "#34507b", "#28426b", "#101e38", true},  // night
    {"#6d8fb8", "#fbd3c4", "#ffffff", "#8fa5c4", "#b0bdd3", "#5c7093", false}, // dawn
    {"#3a4450", "#c9c2b4", "#eeeae2", "#6b7480", "#838a93", "#2c333c", false}, // cloud
}};

QPixmap RenderPeak(int palette, const QString& box, const QSize& size) {
    const Palette& p = Palettes[static_cast<size_t>(std::clamp(palette, 0, PeakPalettes - 1))];
    QString stars;
    if (p.stars) {
        for (int i = 0; i < 46; ++i) {
            stars += QStringLiteral("<circle cx='%1' cy='%2' r='%3' fill='#ffffff' opacity='%4'/>")
                         .arg((i * 347) % 1600)
                         .arg((i * i * 41) % 430)
                         .arg(i % 5 != 0 ? 1.3 : 2.2)
                         .arg(0.35 + (i % 4) * 0.15);
        }
    }
    const auto path = [](const char* fill, double opacity, const char* d) {
        return QStringLiteral("<path fill='%1' opacity='%2' d='%3'/>")
            .arg(QLatin1String(fill))
            .arg(opacity)
            .arg(QLatin1String(d));
    };
    const QString svg =
        QStringLiteral(
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='%1'><defs>"
            "<linearGradient id='s' x1='0' y1='0' x2='0' y2='1'><stop offset='0' "
            "stop-color='%2'/><stop offset='.8' stop-color='%3'/></linearGradient>"
            "<linearGradient id='f' x1='0' y1='0' x2='0' y2='1'><stop offset='.45' "
            "stop-color='%3' stop-opacity='0'/><stop offset='1' stop-color='%3' "
            "stop-opacity='.75'/></linearGradient></defs>"
            "<rect width='1600' height='900' fill='url(#s)'/>")
            .arg(box, QLatin1String(p.sky_top), QLatin1String(p.sky_low)) +
        stars +
        path(p.far_ridge, 0.55,
             "M0 640L120 560 210 600 340 500 430 560 560 470 690 590 820 520 1240 560 1330 480 "
             "1420 540 1510 470 1600 530V900H0z") +
        path(p.light, 1,
             "M520 900C600 800 690 730 760 660L850 540 905 430C935 372 955 325 975 270L998 "
             "205C1008 176 1022 158 1042 148L1066 158C1082 178 1088 204 1102 236L1140 330C1166 "
             "384 1200 424 1232 484L1302 590C1370 676 1450 750 1580 900z") +
        path(p.shade, 1,
             "M1042 148L1066 158C1082 178 1088 204 1102 236L1140 330C1166 384 1200 424 1232 "
             "484L1302 590C1370 676 1450 750 1580 900H1090C1120 800 1072 742 1096 660 1112 600 "
             "1050 548 1068 470 1078 420 1026 372 1040 306 1050 258 1022 214 1042 148z") +
        path(p.shade, 0.42,
             "M975 270L1006 300 990 352 1012 410 960 470 975 540 905 610 925 690 830 770 850 850 "
             "800 900H700C760 820 800 740 850 690L880 600 930 520 925 440 962 372z") +
        path(p.light, 0.5,
             "M1102 236L1112 300 1160 372 1150 430 1210 500 1204 560 1280 640 1290 720 1390 820 "
             "1400 900H1470C1440 800 1360 720 1302 640L1240 530 1190 440 1140 340z") +
        QStringLiteral("<rect width='1600' height='900' fill='url(#f)'/>") +
        path(p.far_ridge, 1,
             "M0 740C160 690 260 730 380 700S640 760 780 750 1050 800 1200 770 1460 740 1600 "
             "700V900H0z") +
        path(p.near_ridge, 1,
             "M0 830C200 780 380 850 600 830S1000 870 1240 840 1500 800 1600 810V900H0z") +
        QStringLiteral("</svg>");
    QByteArray bytes = svg.toUtf8();
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    reader.setScaledSize(size);
    const QImage image = reader.read();
    if (image.isNull()) {
        LOG_ERROR(Frontend, "Home: the drawn cover did not render: {}",
                  reader.errorString().toStdString());
    }
    return QPixmap::fromImage(image);
}

QJsonObject ToJson(const HomePhotos::Background& background) {
    return {{QStringLiteral("photo"), background.photo},
            {QStringLiteral("position"), background.position}};
}

HomePhotos::Background BackgroundFrom(const QJsonObject& object) {
    return {object[QStringLiteral("photo")].toString(),
            std::clamp(object[QStringLiteral("position")].toInt(50), 0, 100)};
}

/// "<key>/<name>": nothing that leaves the photos folder.
bool IsPhotoName(const QString& photo) {
    const QStringList parts = photo.split(QLatin1Char('/'));
    return parts.size() == 2 &&
           std::ranges::none_of(parts, [](const QString& part) {
               return part.isEmpty() || part.startsWith(QLatin1Char('.')) ||
                      part.contains(QLatin1Char('\\')) || part.contains(QLatin1Char(':'));
           });
}

} // namespace

QPixmap PeakCover(int palette, int size) {
    return RenderPeak(palette, QStringLiteral("610 0 860 860"), QSize(size, size));
}

QPixmap PeakBackground(int palette, int width) {
    return RenderPeak(palette, QStringLiteral("0 0 1600 900"), QSize(width, width * 9 / 16));
}

HomePhotos::HomePhotos(std::filesystem::path folder_) : folder{std::move(folder_)} {
    Load();
}

QString HomePhotos::Key(u64 program_id, const QString& path) {
    // An extracted game and its update (both "main") share theirs; a homebrew without a number of
    // its own is told apart by its whole path.
    const QByteArray name =
        (program_id == 0 ? path : QFileInfo(path).fileName()).toLower().toUtf8();
    return QStringLiteral("%1-%2")
        .arg(program_id, 16, 16, QLatin1Char('0'))
        .arg(QString::fromLatin1(
            QCryptographicHash::hash(name, QCryptographicHash::Sha1).toHex().left(8)));
}

void HomePhotos::SetKnown(std::set<QString> keys) {
    known = std::move(keys);
}

QString HomePhotos::Source(const QString& key) const {
    if (games.contains(key) || key.startsWith(QStringLiteral("0000000000000000"))) {
        return key;
    }
    for (const auto& [other, game] : games) {
        if (other.left(16) == key.left(16) && !known.contains(other)) {
            return other;
        }
    }
    return key;
}

HomePhotos::Game HomePhotos::Get(const QString& key) const {
    const auto it = games.find(Source(key));
    if (it == games.end()) {
        return {};
    }
    // Photos deleted by hand from the folder are not there any more.
    Game game = it->second;
    game.album.removeIf([this](const QString& photo) { return File(photo).isEmpty(); });
    if (File(game.cover).isEmpty()) {
        game.cover.clear();
    }
    if (File(game.background.photo).isEmpty()) {
        game.background = {};
    }
    return game;
}

HomePhotos::Game& HomePhotos::Edit(const QString& key) {
    if (!games.contains(key)) {
        games[key] = Get(key);
    }
    return games[key];
}

QString HomePhotos::File(const QString& photo) const {
    if (!IsPhotoName(photo)) {
        return {};
    }
    const QFileInfo info(
        QDir(QString::fromStdString(Common::FS::PathToUTF8String(folder))).filePath(photo));
    return info.isFile() ? info.absoluteFilePath() : QString{};
}

QString HomePhotos::Add(const QString& key, const QString& source) {
    QFile file(source);
    if (file.size() > MaxPhotoBytes || !file.open(QIODevice::ReadOnly)) {
        LOG_WARNING(Frontend, "Home: photo not opened ({} bytes): {}", file.size(),
                    file.errorString().toStdString());
        return {};
    }
    QByteArray bytes = file.readAll();
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true); // a phone's photo says which way is up
    QImage image = reader.read();
#ifdef _WIN32
    if (image.isNull()) {
        image = ReadWithWindows(bytes);
    }
#endif
    if (image.isNull()) {
        LOG_WARNING(Frontend, "Home: photo not read: {}", reader.errorString().toStdString());
        return {};
    }
    if (image.width() > PhotoWidth) {
        image = image.scaledToWidth(PhotoWidth, Qt::SmoothTransformation);
    }
    if (image.hasAlphaChannel()) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(QColor(0x16, 0x18, 0x1b));
        QPainter(&flat).drawImage(0, 0, image);
        image = flat;
    }
    // Named by its content: the same photo added twice is one photo.
    const QString photo =
        key + QLatin1Char('/') +
        QString::fromLatin1(
            QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(16)) +
        QStringLiteral(".jpg");
    const QDir dir(QString::fromStdString(Common::FS::PathToUTF8String(folder)));
    if (File(photo).isEmpty()) {
        QSaveFile out(dir.filePath(photo));
        if (!dir.mkpath(key) || !out.open(QIODevice::WriteOnly) || !image.save(&out, "JPG", 92) ||
            !out.commit()) {
            LOG_ERROR(Frontend, "Home: photo not saved: {}", out.errorString().toStdString());
            return {};
        }
    }
    Game& game = Edit(key);
    if (!game.album.contains(photo)) {
        game.album.append(photo);
    }
    Save();
    return photo;
}

void HomePhotos::SetCover(const QString& key, const QString& photo) {
    Edit(key).cover = photo;
    Save();
}

void HomePhotos::SetBackground(const QString& key, const QString& photo) {
    if (common && !photo.isEmpty()) {
        common = Background{photo};
    } else {
        common.reset();
        Edit(key).background = Background{photo};
    }
    Save();
}

void HomePhotos::SetPosition(const QString& key, int position) {
    position = std::clamp(position, 0, 100);
    if (common) {
        common->position = position;
    } else {
        Edit(key).background.position = position;
    }
    Save();
}

void HomePhotos::SetCommon(std::optional<Background> background) {
    common = std::move(background);
    Save();
}

void HomePhotos::Remove(const QString& key, const QString& photo) {
    const QString file = File(photo);
    Edit(key).album.removeAll(photo);
    if (!file.isEmpty()) {
        QFile::remove(file);
    }
    for (auto& [name, game] : games) {
        game.album.removeAll(photo);
        if (game.cover == photo) {
            game.cover.clear();
        }
        if (game.background.photo == photo) {
            game.background = {};
        }
    }
    if (common && common->photo == photo) {
        common.reset();
    }
    Save();
}

void HomePhotos::SetList(bool list_) {
    list = list_;
    Save();
}

void HomePhotos::Load() {
    QFile file(QString::fromStdString(Common::FS::PathToUTF8String(folder / "photos.json")));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    list = root[QStringLiteral("list")].toBool();
    if (root.contains(QStringLiteral("common"))) {
        common = BackgroundFrom(root[QStringLiteral("common")].toObject());
        if (!common->photo.startsWith(QStringLiteral("peak:")) && File(common->photo).isEmpty()) {
            common.reset();
        }
    }
    const QJsonObject entries = root[QStringLiteral("games")].toObject();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        const QJsonObject entry = it.value().toObject();
        Game game;
        game.cover = entry[QStringLiteral("cover")].toString();
        game.background = BackgroundFrom(entry[QStringLiteral("background")].toObject());
        for (const QJsonValue& photo : entry[QStringLiteral("album")].toArray()) {
            game.album.append(photo.toString());
        }
        games[it.key()] = std::move(game);
    }
}

void HomePhotos::Save() const {
    QJsonObject entries;
    for (const auto& [key, game] : games) {
        if (game.cover.isEmpty() && game.background.photo.isEmpty() && game.album.isEmpty()) {
            continue;
        }
        entries[key] = QJsonObject{{QStringLiteral("cover"), game.cover},
                                   {QStringLiteral("background"), ToJson(game.background)},
                                   {QStringLiteral("album"),
                                    QJsonArray::fromStringList(game.album)}};
    }
    QJsonObject root{{QStringLiteral("list"), list}, {QStringLiteral("games"), entries}};
    if (common) {
        root[QStringLiteral("common")] = ToJson(*common);
    }
    const QString dir = QString::fromStdString(Common::FS::PathToUTF8String(folder));
    QSaveFile file(QDir(dir).filePath(QStringLiteral("photos.json")));
    if (!QDir().mkpath(dir) || !file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument(root).toJson()) < 0 || !file.commit()) {
        LOG_ERROR(Frontend, "Home: photos.json not saved: {}", file.errorString().toStdString());
    }
}

} // namespace FritchiiUi
