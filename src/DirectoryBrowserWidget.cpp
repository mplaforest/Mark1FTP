#include "DirectoryBrowserWidget.h"
#include "TextPromptDialog.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QTableView>
#include <QTextBrowser>
#include <QVBoxLayout>

DirectoryBrowserWidget::DirectoryBrowserWidget(QChar separator, QWidget *parent)
    : QWidget(parent), m_separator(separator) {
    setAcceptDrops(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    // Explorer-style path bar: clickable breadcrumb segments by default; clicking empty
    // space past the segments (or typing a shortcut - none yet) swaps in m_pathEdit, a
    // plain editable field showing the raw path, which swaps back on Enter/Escape/losing
    // focus. Both event-filtered rather than subclassed, consistent with the F5 handling
    // on m_tableView below.
    m_breadcrumb = new QTextBrowser(this);
    m_breadcrumb->setLineWrapMode(QTextEdit::NoWrap);
    m_breadcrumb->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_breadcrumb->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_breadcrumb->setFrameShape(QFrame::NoFrame);
    m_breadcrumb->setFixedHeight(m_breadcrumb->fontMetrics().height() + 10);
    m_breadcrumb->setStyleSheet("QTextBrowser { background: transparent; }");
    m_breadcrumb->installEventFilter(this);
    layout->addWidget(m_breadcrumb);

    m_pathEdit = new QLineEdit(this);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, &DirectoryBrowserWidget::onPathEditReturnPressed);
    m_pathEdit->installEventFilter(this);
    m_pathEdit->hide();
    layout->addWidget(m_pathEdit);

    m_tableView = new QTableView(this);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tableView->verticalHeader()->setVisible(false);
    m_tableView->horizontalHeader()->setStretchLastSection(true);
    m_tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    // No row-separator lines - setShowGrid(false) alone isn't enough, the Windows
    // "vista"/Fluent style still paints a faint native list-row border per item
    // regardless of that property, so it has to be killed explicitly via style sheet too.
    // Compact row height is measured from the actual font rather than a guessed pixel
    // constant, so it stays correct across platforms/DPI/font settings.
    m_tableView->setShowGrid(false);
    m_tableView->setStyleSheet(
        "QTableView { gridline-color: transparent; } QTableView::item { padding: 1px; border: none; }");
    m_tableView->verticalHeader()->setDefaultSectionSize(m_tableView->fontMetrics().height() + 4);
    // Columns are resizable by dragging the header boundary (Interactive is actually
    // already QHeaderView's default, but set explicitly so this doesn't silently regress
    // if that default ever changes).
    m_tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    // Clicking a column header (Name, Size, ...) sorts by it - QSortFilterProxyModel sits
    // between the view and the real EntryModel so the model itself doesn't need its own
    // sort() implementation. Indexes the view hands back are PROXY indexes afterward, so
    // every place below that calls into m_model needs mapToSource() first.
    m_proxyModel = new QSortFilterProxyModel(this);
    m_proxyModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_tableView->setModel(m_proxyModel);
    m_tableView->setSortingEnabled(true);
    m_tableView->sortByColumn(1, Qt::AscendingOrder); // Name column, not the icon column
    m_tableView->installEventFilter(this);
    connect(m_tableView, &QTableView::doubleClicked, this, &DirectoryBrowserWidget::onDoubleClicked);
    connect(m_tableView, &QTableView::customContextMenuRequested, this,
            &DirectoryBrowserWidget::onContextMenuRequested);
    layout->addWidget(m_tableView);
}

void DirectoryBrowserWidget::setModel(EntryModel *model) {
    m_model = model;
    m_proxyModel->setSourceModel(model);
}

bool DirectoryBrowserWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_tableView && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_F5) {
            refresh();
            return true;
        }
    }

    if (watched == m_breadcrumb &&
        (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease)) {
        // Click handling happens on release (so a press-drag-release elsewhere doesn't
        // navigate), but BOTH are consumed - this read-only browser has nothing useful of
        // its own to do with either (no in-place text editing, no selection worth keeping).
        if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            // anchorAt() returns the href text VERBATIM (not a QUrl) - deliberately not
            // using QTextBrowser's own anchorClicked(QUrl) signal, since QUrl parsing would
            // misinterpret a Windows drive letter ("I:/...") as a one-letter URL scheme and
            // silently lose it.
            QString anchor = m_breadcrumb->anchorAt(mouseEvent->pos());
            if (anchor.isEmpty())
                enterPathEditMode();
            else
                navigateTo(anchor);
        }
        return true;
    }

    if (watched == m_pathEdit) {
        if (event->type() == QEvent::KeyPress &&
            static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            exitPathEditMode();
            return true;
        }
        if (event->type() == QEvent::FocusOut) {
            // Clicking away cancels the edit without navigating, same as Explorer's own
            // address bar - a successful Enter already calls exitPathEditMode() itself
            // (harmless if this fires again right after, from the focus that move causes).
            exitPathEditMode();
        }
    }

    return QWidget::eventFilter(watched, event);
}

bool DirectoryBrowserWidget::navigateTo(const QString &path) {
    QString error;
    if (!doListEntries(path, error)) {
        emit statusMessage(error, true);
        return false;
    }
    m_currentPath = path;
    buildBreadcrumb(path);
    emit pathChanged(path);
    return true;
}

void DirectoryBrowserWidget::resetBreadcrumb() {
    m_currentPath.clear();
    m_breadcrumb->clear();
    exitPathEditMode();
}

void DirectoryBrowserWidget::enterPathEditMode() {
    m_pathEdit->setText(m_currentPath);
    m_pathEdit->selectAll();
    m_breadcrumb->hide();
    m_pathEdit->show();
    m_pathEdit->setFocus();
    m_pathEdit->update();
}

void DirectoryBrowserWidget::exitPathEditMode() {
    m_pathEdit->hide();
    m_breadcrumb->show();
    // Explicit repaint, not just show() - m_breadcrumb has its own setStyleSheet() call
    // (see the constructor), and this codebase has already hit a real bug once before
    // where a widget with its own stylesheet silently kept stale painted content after a
    // visibility/palette change until something else happened to repaint it (see
    // AppSettings::applyToApplication()'s unpolish/polish loop) - cheap enough to just
    // force it here too rather than assume show() alone always repaints immediately.
    m_breadcrumb->update();
}

void DirectoryBrowserWidget::onPathEditReturnPressed() {
    // On failure, navigateTo() already emitted a statusMessage error - stays in edit mode
    // (not reverted) so the user can see what they typed and correct it, same as Explorer.
    if (navigateTo(m_pathEdit->text().trimmed()))
        exitPathEditMode();
}

void DirectoryBrowserWidget::refresh() {
    if (!m_currentPath.isEmpty())
        navigateTo(m_currentPath);
}

QString DirectoryBrowserWidget::combinePath(const QString &base, const QString &name) const {
    QString trimmed = base;
    while (trimmed.endsWith(m_separator))
        trimmed.chop(1);
    return trimmed + m_separator + name;
}

QString DirectoryBrowserWidget::parentPath(const QString &path) const {
    QString trimmed = path;
    while (trimmed.size() > 1 && trimmed.endsWith(m_separator))
        trimmed.chop(1);
    int lastSep = trimmed.lastIndexOf(m_separator);
    if (lastSep <= 0)
        return QString(m_separator);
    return trimmed.left(lastSep);
}

bool DirectoryBrowserWidget::isAtRoot(const QString &path) const {
    return path == QString(m_separator) || path.isEmpty();
}

void DirectoryBrowserWidget::buildBreadcrumb(const QString &path) {
    QStringList segments = path.split(m_separator, Qt::SkipEmptyParts);
    QString html = QString("<a href=\"%1\">%1</a>").arg(m_separator);
    QString cumulative;
    for (const QString &segment : segments) {
        cumulative += m_separator + segment;
        html += QString(" %1 <a href=\"%2\">%3</a>")
                    .arg(m_separator)
                    .arg(cumulative.toHtmlEscaped())
                    .arg(segment.toHtmlEscaped());
    }
    setBreadcrumbHtml(html);
}

void DirectoryBrowserWidget::setBreadcrumbHtml(const QString &html) {
    // setHtml(), not setText() - QTextBrowser only registers <a href> anchors (what
    // anchorAt() needs, see eventFilter) when content goes through the HTML-specific setter.
    m_breadcrumb->setHtml(html);
}

void DirectoryBrowserWidget::onDoubleClicked(const QModelIndex &proxyIndex) {
    if (!m_model)
        return;
    int row = m_proxyModel->mapToSource(proxyIndex).row();
    if (m_model->isDirectoryAt(row)) {
        QString name = m_model->nameAt(row);
        QString target = (name == "..") ? parentPath(m_currentPath) : combinePath(m_currentPath, name);
        navigateTo(target);
    } else {
        onFileActivated(combinePath(m_currentPath, m_model->nameAt(row)));
    }
}

void DirectoryBrowserWidget::onContextMenuRequested(const QPoint &pos) {
    if (!m_model)
        return;

    QModelIndex proxyIndex = m_tableView->indexAt(pos);
    // Right-clicking a row that's already part of an existing multi-selection must not
    // collapse that selection down to just the clicked row - only select it alone when it
    // wasn't already selected (e.g. right-clicking empty space, or a row outside the
    // current selection).
    if (proxyIndex.isValid() && !m_tableView->selectionModel()->isSelected(proxyIndex))
        m_tableView->selectRow(proxyIndex.row());

    QModelIndexList selectedProxyRows = m_tableView->selectionModel()->selectedRows();
    QModelIndex index = m_proxyModel->mapToSource(proxyIndex);

    bool hasSelection = index.isValid() && !m_model->isParentEntryAt(index.row());

    QMenu menu(this);
    QAction *newFolderAction = menu.addAction("New Folder...");
    menu.addSeparator();
    QAction *renameAction = menu.addAction("Rename...");
    QAction *deleteAction = menu.addAction(
        selectedProxyRows.size() > 1 ? QString("Delete (%1)").arg(selectedProxyRows.size()) : "Delete");
    // Renaming only makes sense for exactly one target - multi-select still deletes fine,
    // it just doesn't offer a (meaningless) bulk rename.
    renameAction->setEnabled(hasSelection && selectedProxyRows.size() <= 1);
    deleteAction->setEnabled(hasSelection);
    populateExtraContextMenuActions(menu, index, hasSelection);

    QAction *chosen = menu.exec(m_tableView->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == newFolderAction) {
        TextPromptDialog dialog("New Folder", "Folder name:", "", this);
        if (dialog.exec() != QDialog::Accepted || dialog.value().isEmpty())
            return;
        QString error;
        if (!doCreateFolder(combinePath(m_currentPath, dialog.value()), error))
            emit statusMessage("Could not create folder: " + error, true);
        else
            refresh();
    } else if (chosen == renameAction && hasSelection) {
        QString oldName = m_model->nameAt(index.row());
        TextPromptDialog dialog("Rename", "New name:", oldName, this);
        if (dialog.exec() != QDialog::Accepted || dialog.value().isEmpty() || dialog.value() == oldName)
            return;
        QString error;
        if (!doRename(combinePath(m_currentPath, oldName), dialog.value(), error))
            emit statusMessage("Could not rename: " + error, true);
        else
            refresh();
    } else if (chosen == deleteAction && hasSelection) {
        // selectedProxyRows was captured before any deletion happens, and doDelete() only
        // touches the real filesystem/remote side (not m_model) - so every row's mapped
        // source index stays valid for the whole loop, the same way the single-item case
        // always worked.
        QStringList errors;
        int deletedCount = 0;
        for (const QModelIndex &proxyRow : selectedProxyRows) {
            QModelIndex srcIndex = m_proxyModel->mapToSource(proxyRow);
            if (!srcIndex.isValid() || m_model->isParentEntryAt(srcIndex.row()))
                continue;
            QString name = m_model->nameAt(srcIndex.row());
            bool isDir = m_model->isDirectoryAt(srcIndex.row());
            QString error;
            if (doDelete(combinePath(m_currentPath, name), isDir, error))
                ++deletedCount;
            else
                errors << (name + ": " + error);
        }
        if (!errors.isEmpty())
            emit statusMessage("Could not delete: " + errors.join("; "), true);
        if (deletedCount > 0)
            refresh();
    }
}

void DirectoryBrowserWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (acceptsFileDrops() && event->mimeData()->hasUrls())
        event->acceptProposedAction();
    else if (acceptsRemoteDrops() && event->mimeData()->hasFormat(kRemotePathsMimeType))
        event->acceptProposedAction();
}

void DirectoryBrowserWidget::dropEvent(QDropEvent *event) {
    if (acceptsFileDrops() && event->mimeData()->hasUrls()) {
        QStringList paths;
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile())
                paths << url.toLocalFile();
        }
        if (!paths.isEmpty())
            handleDroppedLocalFiles(paths);
        event->acceptProposedAction();
    } else if (acceptsRemoteDrops() && event->mimeData()->hasFormat(kRemotePathsMimeType)) {
        QStringList paths = QString::fromUtf8(event->mimeData()->data(kRemotePathsMimeType))
                                 .split('\n', Qt::SkipEmptyParts);
        if (!paths.isEmpty())
            handleDroppedRemotePaths(paths);
        event->acceptProposedAction();
    }
}
