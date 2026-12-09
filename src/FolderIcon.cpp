#include "FolderIcon.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

QIcon renderIcon(const QPainterPath &path, const QColor &fill, const QColor &outline) {
    const int size = 32;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(outline, 1));
    painter.setBrush(fill);
    painter.drawPath(path);
    painter.end();

    return QIcon(pixmap);
}

} // namespace

QIcon folderIcon() {
    // Same silhouette as ExifBatchEditor's WPF Path data
    // "M1,3 L1,13 L15,13 L15,5 L7,5 L5,3 Z", scaled up 2x into a 32x32 icon.
    QPainterPath path;
    path.moveTo(2, 6);
    path.lineTo(2, 26);
    path.lineTo(30, 26);
    path.lineTo(30, 10);
    path.lineTo(14, 10);
    path.lineTo(10, 6);
    path.closeSubpath();
    return renderIcon(path, QColor("goldenrod"), QColor(120, 90, 10));
}

QIcon fileIcon() {
    // Plain page with a folded top-right corner - simple flat shape, consistent look
    // across platforms rather than relying on each OS's native file-type icon theme.
    QPainterPath path;
    path.moveTo(6, 2);
    path.lineTo(20, 2);
    path.lineTo(26, 8);
    path.lineTo(26, 30);
    path.lineTo(6, 30);
    path.closeSubpath();

    QPainterPath fold;
    fold.moveTo(20, 2);
    fold.lineTo(20, 8);
    fold.lineTo(26, 8);
    path.addPath(fold);

    return renderIcon(path, QColor(235, 235, 235), QColor(140, 140, 140));
}
