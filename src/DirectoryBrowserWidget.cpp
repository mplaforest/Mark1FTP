#include "DirectoryBrowserWidget.h"
#include "TextPromptDialog.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QTableView>
#include <QVBoxLayout>

DirectoryBrowserWidget::DirectoryBrowserWidget(QChar separator, QWidget *parent)
    : QWidget(parent), m_separator(separator) {
    setAcceptDrops(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_toolbarLayout = new QHBoxLayout();
    auto *upButton = new QPushButton(QString::fromUtf8("\xE2\xAC\x86"), this); // U+2B06 up arrow
    upButton->setToolTip("Up");
    upButton->setFixedWidth(32);
    connect(upButton, &QPushButton::clicked, this, &DirectoryBrowserWidget::onUpClicked);
    m_toolbarLayout->addWidget(upButton);
    m_toolbarLayout->addStretch(1);
    layout->addLayout(m_toolbarLayout);

    m_breadcrumb = new QLabel(this);
    m_breadcrumb->setTextFormat(Qt::RichText);
    m_breadcrumb->setWordWrap(true);
    connect(m_breadcrumb, &QLabel::linkActivated, this,
            &DirectoryBrowserWidget::onBreadcrumbLinkActivated);
    layout->addWidget(m_breadcrumb);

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

void DirectoryBrowserWidget::addToolbarWidget(QWidget *widget) {
    m_toolbarLayout->addWidget(widget);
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
    return QWidget::eventFilter(watched, event);
}

void DirectoryBrowserWidget::navigateTo(const QString &path) {
    QString error;
    if (!doListEntries(path, error)) {
        emit statusMessage(error, true);
        return;
    }
    m_currentPath = path;
    buildBreadcrumb(path);
    emit pathChanged(path);
}

void DirectoryBrowserWidget::resetBreadcrumb() {
    m_currentPath.clear();
    m_breadcrumb->clear();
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

void DirectoryBrowserWidget::onUpClicked() {
    if (!isAtRoot(m_currentPath))
        navigateTo(parentPath(m_currentPath));
}

void DirectoryBrowserWidget::onBreadcrumbLinkActivated(const QString &link) {
    navigateTo(link);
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
    m_breadcrumb->setText(html);
}

void DirectoryBrowserWidget::setBreadcrumbHtml(const QString &html) {
    m_breadcrumb->setText(html);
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
