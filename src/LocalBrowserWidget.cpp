#include "LocalBrowserWidget.h"

#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTableView>

namespace {
// Sentinel path for the virtual "This PC" level above every real drive root - never a
// real filesystem location, so it can't collide with an actual path.
const QString kThisPc = QStringLiteral("This PC");
} // namespace

LocalBrowserWidget::LocalBrowserWidget(QWidget *parent) : DirectoryBrowserWidget('/', parent) {
    m_model = new LocalEntryModel(this);
    setModel(m_model);

    tableView()->setDragEnabled(true);
    tableView()->setDragDropMode(QAbstractItemView::DragOnly);

    navigateTo(initialPath());
}

QString LocalBrowserWidget::initialPath() const {
    return QDir::homePath();
}

bool LocalBrowserWidget::doListEntries(const QString &path, QString &error) {
    if (path == kThisPc) {
        // Every available drive (C:, D:, ... on Windows; just "/" on a single-root OS) -
        // nothing "above" This PC, so no synthetic ".." row.
        m_model->setEntries(QDir::drives(), false);
        return true;
    }

    QDir dir(path);
    if (!dir.exists()) {
        error = "Directory does not exist.";
        return false;
    }
    QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                               QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    // Always has a parent now, even at a drive root - This PC sits above it.
    m_model->setEntries(entries, true);
    return true;
}

bool LocalBrowserWidget::doCreateFolder(const QString &path, QString &error) {
    // Guarded explicitly rather than trusting combinePath()'s This-PC special case to
    // fail safely on its own - at This PC, combinePath(kThisPc, newName) would otherwise
    // return newName AS-IS (not meaningfully combined with anything), and QDir().mkdir()
    // would create it relative to the process's current working directory - not a
    // mistake worth letting happen even once.
    if (currentPath() == kThisPc) {
        error = "Choose a drive first.";
        return false;
    }
    if (!QDir().mkdir(path)) {
        error = "The folder could not be created.";
        return false;
    }
    return true;
}

bool LocalBrowserWidget::doRename(const QString &path, const QString &newName, QString &error) {
    if (currentPath() == kThisPc) {
        error = "Drives can't be renamed.";
        return false;
    }
    QString parent = QFileInfo(path).absolutePath();
    if (!QDir().rename(path, parent + '/' + newName)) {
        error = "The item could not be renamed.";
        return false;
    }
    return true;
}

bool LocalBrowserWidget::doDelete(const QString &path, bool isDirectory, QString &error) {
    // Explicitly refused rather than relying on the OS to reject deleting a drive root -
    // QDir::removeRecursively() on "C:/" is not a mistake worth risking even once.
    if (currentPath() == kThisPc) {
        error = "Drives can't be deleted.";
        return false;
    }
    bool ok = isDirectory ? QDir(path).removeRecursively() : QFile::remove(path);
    if (!ok) {
        error = "The item could not be deleted.";
        return false;
    }
    return true;
}

QString LocalBrowserWidget::combinePath(const QString &base, const QString &name) const {
    // At This PC, each row's "name" (see LocalEntryModel's displayName() fallback) IS
    // already a drive's own full path (e.g. "C:/") - QDir::absoluteFilePath would instead
    // try to resolve it AS IF relative to This PC, which isn't a real directory at all.
    if (base == kThisPc)
        return name;
    return QDir(base).absoluteFilePath(name);
}

QString LocalBrowserWidget::parentPath(const QString &path) const {
    if (QFileInfo(path).isRoot())
        return kThisPc;
    QDir dir(path);
    if (!dir.cdUp())
        return kThisPc;
    return dir.absolutePath();
}

bool LocalBrowserWidget::isAtRoot(const QString &path) const {
    return path == kThisPc;
}

void LocalBrowserWidget::buildBreadcrumb(const QString &path) {
    QString html = QString("<a href=\"%1\">This PC</a>").arg(kThisPc.toHtmlEscaped());

    if (path != kThisPc) {
        // Windows paths have the drive letter as their own first segment with no
        // leading separator (unlike the remote pane's always-absolute Unix paths), so
        // cumulative is rebuilt by appending rather than always prefixing with '/'.
        QString cumulative;
        for (const QString &segment : path.split('/', Qt::SkipEmptyParts)) {
            cumulative = cumulative.isEmpty() ? segment + '/' : cumulative + segment + '/';
            html += QString(" / <a href=\"%1\">%2</a>")
                        .arg(cumulative.toHtmlEscaped(), segment.toHtmlEscaped());
        }
    }

    setBreadcrumbHtml(html);
}

void LocalBrowserWidget::onFileActivated(const QString &path) {
    emit fileActivatedForUpload(path);
}

void LocalBrowserWidget::handleDroppedRemotePaths(const QStringList &remotePaths) {
    emit remoteDownloadRequested(remotePaths);
}
