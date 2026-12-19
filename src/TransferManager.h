#pragma once

#include "RemoteClient.h"

#include <QHash>
#include <QObject>
#include <QSet>

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

// Multi-threaded upload/download queue - mirrors ExifBatchEditor's UploadDroppedFilesAsync:
// up to AppSettings::concurrentTransfers() (File > Transfer > Concurrent Transfers, 1-5)
// independently-cloned connections pull tasks off one shared queue until it's empty
// (round-robin via contention rather than static pre-assigned buckets, which balances
// naturally when files vary in size). Each worker is a plain std::thread; Qt's
// signal/slot system marshals its progress/status signals back to the GUI thread
// automatically since TransferManager itself lives there.
class TransferManager : public QObject {
    Q_OBJECT
public:
    explicit TransferManager(QObject *parent = nullptr);
    ~TransferManager() override;

    // Not owned, and must already be connected - TransferManager clones it per worker.
    void setClient(IRemoteClient *client) { m_client = client; }

    void enqueueUpload(const QString &localPath, const QString &remoteDir);
    void enqueueDownload(const QString &remotePath, const QString &localPath);

    // Stops any in-flight transfer at its next clean chunk boundary and leaves it (and
    // everything still queued) sitting as Paused/Pending - Resume() picks back up exactly
    // where each one left off (every uploadFile/downloadFile call is resume-aware; nothing
    // extra needs remembering here). Does nothing to tasks that already finished.
    void pause();
    void resume();

    // Cancels in-flight work at its next clean chunk boundary AND discards everything
    // still queued (marked Canceled, not resumed later) - unlike pause(), there is no way
    // back for canceled work short of dropping the files in again.
    void stop();

    // Re-queues every task currently in the Error state as a fresh Pending task (clearing
    // its error) and starts workers back up if needed. Tasks in any other state are left
    // alone.
    void retryFailed();

    bool isPaused() const { return m_pauseRequested.load(); }
    bool hasFailedTasks();
    bool hasOutstandingWork(); // pending queue non-empty, or a worker is still active

    // What to do about a file whose name already exists at the destination - asked via
    // conflictPrompt the first time a genuinely new (never-before-attempted) task turns
    // out to collide with something already there. The "All" variants apply for the rest
    // of the current batch only (reset whenever a fresh batch starts - see enqueueUpload/
    // enqueueDownload), never permanently across unrelated future transfers.
    enum class ConflictChoice { Overwrite, Skip, OverwriteAll, SkipAll };

    // Supplies the Overwrite/Skip/Overwrite All/Skip All prompt - wired once by
    // SessionWidget. Called from whichever WORKER thread needs an answer via
    // QMetaObject::invokeMethod(..., Qt::BlockingQueuedConnection), which runs it on this
    // object's own (GUI) thread and blocks only the calling worker until it returns - safe
    // to show a real Qt dialog from inside it. Left null-safe (defaults to Overwrite, the
    // old pre-conflict-check behavior) so this class has no hard dependency on any
    // particular dialog implementation.
    std::function<ConflictChoice(const QString &fileName)> conflictPrompt;

    // Cumulative across the whole connected session (since the last resetSessionTally()
    // call - see SessionWidget::onConnectRequested), NOT reset when a fresh batch clears
    // the transfer table's rows - this is what lets a session-wide tally label keep
    // counting across multiple upload/download batches even though the table itself only
    // ever shows the current and most recent ones.
    int sessionUploadedCount() const { return m_sessionUploaded.load(); }
    int sessionUploadFailedCount() const { return m_sessionUploadFailed.load(); }
    int sessionDownloadedCount() const { return m_sessionDownloaded.load(); }
    int sessionDownloadFailedCount() const { return m_sessionDownloadFailed.load(); }
    void resetSessionTally();

signals:
    void itemAdded(qint64 id, const QString &fileName, const QString &direction);
    void itemProgress(qint64 id, qint64 transferred, qint64 total);
    void itemStatus(qint64 id, const QString &status);
    void transferFinished(); // one file completed (success or failure) - browser should refresh

    // Fire once per UPLOAD/DOWNLOAD batch (not per file) - when the last transfer of that
    // kind that was pending at some point finishes, whether the batch was one file or
    // several queued/dropped together. Uploads and downloads are tracked independently -
    // a batch of one kind finishing doesn't affect a still-in-flight batch of the other.
    void allUploadsFinished(int succeeded, int failed);
    void allDownloadsFinished(int succeeded, int failed);

    // Fired whenever pause/resume/stop/retry (or a task settling into Error/clearing out
    // of it) might have changed what the Pause/Resume/Stop/Retry Failed buttons should
    // show - SessionWidget re-reads isPaused()/hasFailedTasks()/hasOutstandingWork() and
    // updates their enabled state in response, rather than this signal carrying the answer
    // itself.
    void queueStateChanged();

    // Fired the instant a task reaches Done - SessionWidget removes its row from the
    // transfer table entirely rather than just updating its status text, so a completed
    // transfer doesn't linger in the list. Error/Canceled/Skipped rows are deliberately
    // NOT removed this way (still reported via itemStatus) since those need the user's
    // attention (Retry Failed, reviewing what was skipped).
    void itemRemoved(qint64 id);

    // Fired right before the first task of a genuinely fresh batch is added (nothing else
    // pending or active anywhere in the queue at that moment) - SessionWidget clears the
    // whole transfer table in response, so old Error/Canceled/Skipped rows from a previous,
    // already-finished batch don't just accumulate forever. Does NOT fire for a file
    // dropped onto an already-running/paused queue, which still just appends as before.
    void batchReset();

private:
    enum class TaskState { Pending, Active, Paused, Done, Error, Canceled, Skipped };

    struct Task {
        qint64 id;
        bool isUpload;
        QString localPath;
        QString remoteDir;     // upload destination directory
        QString remoteFileName; // upload destination filename
        QString remotePath;    // download source (full path)
        QString fileName;      // for display
        TaskState state = TaskState::Pending;
        // Set the first (and only the first) time this task is dequeued for transfer -
        // guards the name-conflict check so a file the user already made a decision about
        // doesn't get asked again on every Pause/Resume or Retry Failed of the SAME task.
        bool conflictChecked = false;
    };

    void ensureWorkersRunning();
    void workerThreadMain();
    // Called by a worker right before it exits (queue drained, or paused). When this was
    // the last active worker AND a stop() is still winding down, clears that stop state and
    // gives any work enqueued during the drain a chance to start - see stop()'s own comment.
    void onWorkerExiting();
    void updateCancelFlag(); // recomputes m_cancelFlag from pause/stop request state

    // Emits batchReset() and clears all per-batch conflict state exactly once, the moment
    // the first task of a genuinely fresh batch is about to be added - shared by
    // enqueueUpload/enqueueDownload so both directions reset the same way.
    void resetBatchStateIfIdle();

    // Checked once per task, the first time it's actually dequeued for transfer (see
    // Task::conflictChecked). A destination already occupied by this exact name is NOT
    // necessarily the same file as a prior paused/failed attempt of THIS task (that case
    // never reaches here - conflictChecked is already true by then); it could just as
    // easily be a completely unrelated file that happens to share a name. Blindly
    // resuming/overwriting onto that would silently corrupt it, so this asks before ever
    // touching it. Returns false if the task should be Skipped instead of transferred.
    bool resolveConflict(IRemoteClient *client, qint64 id, const Task &task);
    ConflictChoice decideConflictChoice(const QString &fileName); // call only while m_conflictMutex is held

    // Tracks one batch (uploads and downloads counted separately, see m_uploadBatch/
    // m_downloadBatch below) under its own mutex - not atomics, since the "decrement,
    // check for zero, read-and-reset the tallies" sequence needs to happen as one atomic
    // step, not three separate ones, or a new enqueue landing in between could interleave
    // with the reset and undercount the NEXT batch. Resets itself to zero the moment a
    // batch completes, so a later batch starts counting fresh.
    struct BatchTracker {
        std::mutex mutex;
        int pending = 0;
        int succeeded = 0;
        int failed = 0;
    };

    // Records one task's outcome in the given tracker. Returns true (with succeeded/failed
    // set to that batch's final tally) exactly once per batch - for whichever task happens
    // to be the last one pending when it completes.
    static bool recordBatchOutcome(BatchTracker &batch, bool ok, int &succeeded, int &failed);

    IRemoteClient *m_client = nullptr; // not owned
    std::mutex m_mutex; // protects m_tasksById and m_pendingIds together

    // Every task ever enqueued, retained for its whole lifetime (not just while pending) -
    // unlike the original design, Stop/Pause/Retry Failed all need to find a task's
    // original parameters again after it has left the pending queue, so nothing is ever
    // erased from here; only Task::state changes.
    std::map<qint64, Task> m_tasksById;
    std::deque<qint64> m_pendingIds; // ids in m_tasksById ready for a worker to pick up

    std::vector<std::thread> m_workers;
    std::atomic<int> m_activeWorkers{0};
    qint64 m_nextId = 1;

    // Pause and Stop share one cancel flag (m_cancelFlag) passed into every uploadFile/
    // downloadFile call - a worker that sees it return false afterward tells the two apart
    // from m_pauseRequested/m_stopRequested (never from anything the transfer call itself
    // returned) to decide whether the task becomes Paused (resumable) or Canceled (not).
    std::atomic<bool> m_pauseRequested{false};
    std::atomic<bool> m_stopRequested{false};
    std::atomic<bool> m_cancelFlag{false};

    BatchTracker m_uploadBatch;
    BatchTracker m_downloadBatch;

    // Session-wide tallies - see sessionUploadedCount() etc. above. Plain atomics (not
    // behind m_mutex) since they're simple independent counters, incremented from whichever
    // worker thread just settled a task and read from the GUI thread for display.
    std::atomic<int> m_sessionUploaded{0};
    std::atomic<int> m_sessionUploadFailed{0};
    std::atomic<int> m_sessionDownloaded{0};
    std::atomic<int> m_sessionDownloadFailed{0};

    // Per-BATCH conflict-resolution state, reset together in resetBatchStateIfIdle():
    // m_batchOverwriteAll remembers an "All" choice for the rest of this batch only, never
    // persisting into an unrelated later batch; m_existingNamesByDir caches one directory
    // listing per remote upload folder actually touched this batch rather than re-listing
    // per file (downloads need no such cache - a destination conflict there is just a
    // local QFileInfo::exists() check, no network round trip). Guarded by its own mutex,
    // separate from m_mutex, so a slow directory listing or a modal prompt waiting on the
    // user never blocks unrelated queue operations (enqueue/pause/stop/other workers
    // dequeuing their own next task) - only another worker that ALSO needs to resolve a
    // conflict waits here.
    std::mutex m_conflictMutex;
    int m_batchOverwriteAll = 0; // 0 = ask each time, 1 = always overwrite, 2 = always skip
    QHash<QString, QSet<QString>> m_existingNamesByDir;
};
