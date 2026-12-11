#include "devicebackend.h"

#include <QThread>

#include "deviceworker.h"

DeviceBackend::DeviceBackend(QObject *parent)
    : QObject(parent)
    , m_thread(new QThread(this))
    , m_worker(new DeviceWorker)
{
    m_worker->moveToThread(m_thread);

    connect(this, &DeviceBackend::initRequested, m_worker, &DeviceWorker::init);
    connect(this, &DeviceBackend::refreshAllRequested, m_worker, &DeviceWorker::refreshAll);
    connect(this, &DeviceBackend::refreshStatusRequested, m_worker, &DeviceWorker::refreshStatus);
    connect(this, &DeviceBackend::playRequested, m_worker, &DeviceWorker::play);
    connect(this, &DeviceBackend::pauseRequested, m_worker, &DeviceWorker::pause);
    connect(this, &DeviceBackend::stopRequested, m_worker, &DeviceWorker::stop);
    connect(this, &DeviceBackend::nextRequested, m_worker, &DeviceWorker::next);
    connect(this, &DeviceBackend::prevRequested, m_worker, &DeviceWorker::prev);
    connect(this, &DeviceBackend::restartRequested, m_worker, &DeviceWorker::restart);
    connect(this, &DeviceBackend::ffRequested, m_worker, &DeviceWorker::fastForward);
    connect(this, &DeviceBackend::rewRequested, m_worker, &DeviceWorker::rewind);
    connect(this, &DeviceBackend::gotoRequested, m_worker, &DeviceWorker::gotoTrack);
    connect(this, &DeviceBackend::renameTrackRequested, m_worker, &DeviceWorker::renameTrack);
    connect(this, &DeviceBackend::renameDiscRequested, m_worker, &DeviceWorker::renameDisc);
    connect(this, &DeviceBackend::deleteTrackRequested, m_worker, &DeviceWorker::deleteTrack);
    connect(this, &DeviceBackend::moveTrackRequested, m_worker, &DeviceWorker::moveTrack);
    connect(this, &DeviceBackend::createGroupRequested, m_worker, &DeviceWorker::createGroup);
    connect(this, &DeviceBackend::deleteGroupRequested, m_worker, &DeviceWorker::deleteGroup);
    connect(this, &DeviceBackend::renameGroupRequested, m_worker, &DeviceWorker::renameGroup);
    connect(this, &DeviceBackend::putTrackRequested, m_worker, &DeviceWorker::putTrackInGroup);
    connect(this, &DeviceBackend::moveGroupRequested, m_worker, &DeviceWorker::moveGroup);
    connect(this, &DeviceBackend::wipeRequested, m_worker, &DeviceWorker::wipe);
    connect(this, &DeviceBackend::recordRequested, m_worker, &DeviceWorker::recordFile);

    connect(m_worker, &DeviceWorker::deviceChanged, this, [this](const QString &name) {
        setDeviceName(name);
    });
    connect(m_worker, &DeviceWorker::statusChanged, this,
            [this](const QString &status, int track, const QString &position) {
                setStatus(status, track, position);
            });
    connect(m_worker, &DeviceWorker::discChanged, this,
            [this](const QString &title, const QString &capacity) { setDisc(title, capacity); });
    connect(m_worker, &DeviceWorker::tracksChanged, this, [this](const QVariantList &tracks) {
        m_tracks = tracks;
        emit tracksChanged();
    });
    connect(m_worker, &DeviceWorker::groupsChanged, this, [this](const QVariantList &groups) {
        m_groups = groups;
        emit groupsChanged();
    });
    connect(m_worker, &DeviceWorker::busyChanged, this, [this](bool busy) { setBusy(busy); });
    connect(m_worker, &DeviceWorker::progressChanged, this, [this](double fraction) {
        setProgress(fraction);
    });
    connect(m_worker, &DeviceWorker::notification, this,
            [this](const QString &message, bool isError) {
                setMessage(message, isError);
                m_messageIsError = isError;
            });
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(&m_statusTimer, &QTimer::timeout, this, [this]() {
        if (m_hasDevice && !m_busy)
            emit refreshStatusRequested();
    });
    m_statusTimer.start(5000);

    m_thread->start();
    emit initRequested();
}

DeviceBackend::~DeviceBackend()
{
    m_thread->quit();
    m_thread->wait();
}

void DeviceBackend::setDeviceName(const QString &v)
{
    bool has = v != QStringLiteral("No device");
    if (m_deviceName == v && m_hasDevice == has)
        return;
    m_deviceName = v;
    emit deviceNameChanged();
    if (m_hasDevice != has) {
        m_hasDevice = has;
        emit hasDeviceChanged();
    }
}

void DeviceBackend::setStatus(const QString &status, int track, const QString &position)
{
    if (m_statusText != status) {
        m_statusText = status;
        emit statusTextChanged();
    }
    if (m_currentTrack != track) {
        m_currentTrack = track;
        emit currentTrackChanged();
    }
    if (m_positionText != position) {
        m_positionText = position;
        emit positionTextChanged();
    }
}

void DeviceBackend::setDisc(const QString &title, const QString &capacity)
{
    if (m_discTitle != title) {
        m_discTitle = title;
        emit discTitleChanged();
    }
    if (m_capacityText != capacity) {
        m_capacityText = capacity;
        emit capacityTextChanged();
    }
}

void DeviceBackend::setBusy(bool v)
{
    if (m_busy == v)
        return;
    m_busy = v;
    emit busyChanged();
}

void DeviceBackend::setProgress(double v)
{
    if (qFuzzyCompare(m_recordProgress, v))
        return;
    m_recordProgress = v;
    emit recordProgressChanged();
}

void DeviceBackend::setMessage(const QString &v, bool isError)
{
    Q_UNUSED(isError)
    if (m_message == v)
        return;
    m_message = v;
    emit messageChanged();
}

void DeviceBackend::refreshAll() { emit refreshAllRequested(); }
void DeviceBackend::play() { emit playRequested(); }
void DeviceBackend::pause() { emit pauseRequested(); }
void DeviceBackend::stop() { emit stopRequested(); }
void DeviceBackend::nextTrack() { emit nextRequested(); }
void DeviceBackend::prevTrack() { emit prevRequested(); }
void DeviceBackend::restartTrack() { emit restartRequested(); }
void DeviceBackend::fastForward() { emit ffRequested(); }
void DeviceBackend::rewind() { emit rewRequested(); }
void DeviceBackend::gotoTrack(int track) { emit gotoRequested(track); }
void DeviceBackend::renameTrack(int track, const QString &title) { emit renameTrackRequested(track, title); }
void DeviceBackend::renameDisc(const QString &title) { emit renameDiscRequested(title); }
void DeviceBackend::deleteTrack(int track) { emit deleteTrackRequested(track); }
void DeviceBackend::moveTrack(int from, int to) { emit moveTrackRequested(from, to); }
void DeviceBackend::createGroup(const QString &name) { emit createGroupRequested(name); }
void DeviceBackend::deleteGroup(int index) { emit deleteGroupRequested(index); }
void DeviceBackend::renameGroup(int index, const QString &name) { emit renameGroupRequested(index, name); }
void DeviceBackend::putTrackInGroup(int track, int group) { emit putTrackRequested(track, group); }
void DeviceBackend::moveGroup(int group, int track) { emit moveGroupRequested(group, track); }
void DeviceBackend::wipe() { emit wipeRequested(); }
void DeviceBackend::recordFile(const QString &path, const QString &title) { emit recordRequested(path, title); }
