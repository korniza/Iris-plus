#include "app/photo.hpp"

#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>

#include <algorithm>

#include "app/files.hpp"

namespace qrqdelta::app {

QByteArray small_photo(const QString& name, const QByteArray& content) {
    if (!is_photo(name) || content.size() <= SMALL_PHOTO_FROM) return {};
    QBuffer in(const_cast<QByteArray*>(&content));
    in.open(QIODevice::ReadOnly);
    QImageReader r(&in);
    r.setAutoTransform(true);  // upright: a phone writes which way it was held beside the picture, and that goes
    const QSize full = r.size();
    const int side = std::max(full.width(), full.height());
    if (full.isValid() && side > SMALL_PHOTO_SIDE) r.setScaledSize(full.scaled(SMALL_PHOTO_SIDE, SMALL_PHOTO_SIDE, Qt::KeepAspectRatio));
    QImage image = r.read();
    if (image.isNull()) return {};
    if (std::max(image.width(), image.height()) > SMALL_PHOTO_SIDE)
        image = image.scaled(SMALL_PHOTO_SIDE, SMALL_PHOTO_SIDE, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage flat(image.size(), QImage::Format_RGB32);  // a fresh image: none of the old one's texts, and white where it was clear
    flat.fill(Qt::white);
    QPainter(&flat).drawImage(0, 0, image);
    QByteArray out;
    QBuffer o(&out);
    o.open(QIODevice::WriteOnly);
    if (!flat.save(&o, "JPG", SMALL_PHOTO_QUALITY) || out.size() >= content.size()) return {};
    return out;
}

QString small_photo_name(const QString& name) { return QFileInfo(name).completeBaseName() + QStringLiteral(".jpg"); }

}  // namespace qrqdelta::app
