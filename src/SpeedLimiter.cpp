#include "SpeedLimiter.h"

#include <QThread>

SpeedLimiter::SpeedLimiter(qint64 bytesPerSecond) : m_bytesPerSecond(bytesPerSecond) {
    if (m_bytesPerSecond > 0)
        m_timer.start();
}

void SpeedLimiter::throttle(qint64 bytesJustTransferred) {
    if (m_bytesPerSecond <= 0)
        return;

    m_totalBytes += bytesJustTransferred;
    qint64 elapsedMs = m_timer.elapsed();
    qint64 expectedMsForBytesSoFar = (m_totalBytes * 1000) / m_bytesPerSecond;
    if (expectedMsForBytesSoFar > elapsedMs)
        QThread::msleep((unsigned long)(expectedMsForBytesSoFar - elapsedMs));
}
