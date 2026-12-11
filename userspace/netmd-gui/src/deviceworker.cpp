#include "deviceworker.h"

#include <QFile>
#include <QFileInfo>

#include "netmd_core.h"
#include "netmd_secure.h"

namespace {
QString fmtPosition(const struct netmd_status &st)
{
    return QStringLiteral("%1:%2:%3.%4")
        .arg(st.hour)
        .arg(st.minute, 2, 10, QLatin1Char('0'))
        .arg(st.second, 2, 10, QLatin1Char('0'))
        .arg(st.frame, 2, 10, QLatin1Char('0'));
}

QString fmtTime(const struct netmd_time &t)
{
    return QStringLiteral("%1:%2:%3.%4")
        .arg(t.hour)
        .arg(t.minute, 2, 10, QLatin1Char('0'))
        .arg(t.second, 2, 10, QLatin1Char('0'))
        .arg(t.frame, 2, 10, QLatin1Char('0'));
}
} // namespace

DeviceWorker::DeviceWorker(QObject *parent)
    : QObject(parent)
{
}

DeviceWorker::~DeviceWorker()
{
    if (m_dev)
        netmd_close(m_dev);
    if (m_ctx)
        netmd_context_deinit(m_ctx);
}

void DeviceWorker::init()
{
    (void)ensureOpen();
    if (m_dev) {
        emitStatus();
        emitDisc();
        emitTracks();
    }
}

bool DeviceWorker::ensureOpen()
{
    struct netmd_device_info infos[16];
    int count;

    if (m_dev)
        return true;
    if (!m_ctx && netmd_context_init(&m_ctx) < 0)
        return false;
    count = netmd_device_list(m_ctx, infos, 16);
    if (count < 1) {
        emit deviceChanged(QStringLiteral("No device"));
        return false;
    }
    if (netmd_open(m_ctx, 0, &m_dev) < 0) {
        emit deviceChanged(QStringLiteral("No device"));
        emit notification(QStringLiteral("Cannot open the device. Is it claimed by another program?"), true);
        return false;
    }
    QString name = QString::fromLatin1(infos[0].product_name);
    if (name.isEmpty())
        name = QStringLiteral("NetMD Walkman");
    emit deviceChanged(name);
    return true;
}

void DeviceWorker::emitStatus()
{
    struct netmd_status st {};

    if (!m_dev)
        return;
    if (netmd_get_status(m_dev, &st) < 0) {
        emit statusChanged(QStringLiteral("unknown"), 0, QString());
        return;
    }
    emit statusChanged(QString::fromLatin1(netmd_status_name(st.operating_status)),
                       (int)st.track, fmtPosition(st));
}

void DeviceWorker::emitDisc()
{
    char title[256] = {0};
    struct netmd_disc_capacity cap {};
    struct netmd_disc_info info {};
    QVariantList groups;
    QString capacityText;

    if (!m_dev)
        return;
    (void)netmd_get_disc_title(m_dev, title, sizeof(title));
    if (netmd_get_disc_capacity(m_dev, &cap) == 0) {
        capacityText = QStringLiteral("Available %1 of %2").arg(fmtTime(cap.available), fmtTime(cap.total));
    }
    emit discChanged(QString::fromLatin1(title), capacityText);

    if (netmd_get_disc_info(m_dev, &info) == 0) {
        for (int i = 0; i < info.group_count; i++) {
            const struct netmd_group &g = info.groups[i];
            QString range;
            if (g.start) {
                range = g.finish && g.finish != g.start
                    ? QStringLiteral("%1-%2").arg(g.start).arg(g.finish)
                    : QString::number(g.start);
            }
            groups.append(QVariantMap{
                {QStringLiteral("index"), i},
                {QStringLiteral("name"), QString::fromLatin1(g.name)},
                {QStringLiteral("range"), range},
            });
        }
    }
    emit groupsChanged(groups);
}

void DeviceWorker::emitTracks()
{
    QVariantList tracks;

    if (!m_dev) {
        emit tracksChanged(tracks);
        return;
    }
    for (unsigned int track = 1; track <= 99; track++) {
        char title[256] = {0};
        struct netmd_track_time tt {};
        if (netmd_get_track_title(m_dev, track, title, sizeof(title)) < 0)
            break;
        QString timeText;
        if (netmd_get_track_time(m_dev, track, &tt) == 0) {
            timeText = QStringLiteral("%1:%2.%3")
                           .arg(tt.minute)
                           .arg(tt.second, 2, 10, QLatin1Char('0'))
                           .arg(tt.tenth);
        }
        tracks.append(QVariantMap{
            {QStringLiteral("number"), (int)track},
            {QStringLiteral("title"), QString::fromLatin1(title)},
            {QStringLiteral("timeText"), timeText},
        });
    }
    emit tracksChanged(tracks);
}

void DeviceWorker::refreshAll()
{
    if (!ensureOpen())
        return;
    emitStatus();
    emitDisc();
    emitTracks();
}

void DeviceWorker::refreshStatus()
{
    if (ensureOpen())
        emitStatus();
}

#define SIMPLE_ACTION(name, call)     void DeviceWorker::name()     {         if (ensureOpen() && call < 0)             emit notification(QStringLiteral("Device command failed."), true);         emitStatus();     }

SIMPLE_ACTION(play, netmd_play(m_dev))
SIMPLE_ACTION(pause, netmd_pause(m_dev))
SIMPLE_ACTION(stop, netmd_stop(m_dev))
SIMPLE_ACTION(next, netmd_next(m_dev))
SIMPLE_ACTION(prev, netmd_prev(m_dev))
SIMPLE_ACTION(restart, netmd_restart(m_dev))
SIMPLE_ACTION(fastForward, netmd_fast_forward(m_dev))
SIMPLE_ACTION(rewind, netmd_rewind(m_dev))

#undef SIMPLE_ACTION

void DeviceWorker::gotoTrack(int track)
{
    if (ensureOpen() && netmd_goto(m_dev, (unsigned int)track) < 0)
        emit notification(QStringLiteral("Device command failed."), true);
    emitStatus();
}

void DeviceWorker::renameTrack(int track, const QString &title)
{
    if (!ensureOpen())
        return;
    if (netmd_set_track_title(m_dev, (unsigned int)track, title.toLatin1().constData()) < 0)
        emit notification(QStringLiteral("Rename failed."), true);
    emitTracks();
}

void DeviceWorker::renameDisc(const QString &title)
{
    if (!ensureOpen())
        return;
    if (netmd_set_disc_title(m_dev, title.toLatin1().constData()) < 0)
        emit notification(QStringLiteral("Rename failed."), true);
    emitDisc();
}

void DeviceWorker::deleteTrack(int track)
{
    if (!ensureOpen())
        return;
    if (netmd_delete_track(m_dev, (unsigned int)track) < 0) {
        emit notification(QStringLiteral("Delete failed."), true);
        return;
    }
    emitTracks();
    emitStatus();
}

void DeviceWorker::moveTrack(int from, int to)
{
    if (!ensureOpen())
        return;
    if (netmd_move_track(m_dev, (unsigned int)from, (unsigned int)to) < 0) {
        emit notification(QStringLiteral("Move failed."), true);
        return;
    }
    emitTracks();
    emitStatus();
}

void DeviceWorker::createGroup(const QString &name)
{
    if (ensureOpen() && netmd_create_group(m_dev, name.toLatin1().constData()) < 0)
        emit notification(QStringLiteral("Group creation failed."), true);
    emitDisc();
}

void DeviceWorker::deleteGroup(int index)
{
    if (ensureOpen() && netmd_delete_group(m_dev, index) < 0)
        emit notification(QStringLiteral("Group deletion failed."), true);
    emitDisc();
}

void DeviceWorker::renameGroup(int index, const QString &name)
{
    if (ensureOpen() && netmd_rename_group(m_dev, index, name.toLatin1().constData()) < 0)
        emit notification(QStringLiteral("Group rename failed."), true);
    emitDisc();
}

void DeviceWorker::putTrackInGroup(int track, int group)
{
    if (!ensureOpen())
        return;
    if (netmd_put_track_in_group(m_dev, (unsigned int)track, group) < 0) {
        emit notification(QStringLiteral("Move into group failed."), true);
        return;
    }
    emitTracks();
    emitDisc();
}

void DeviceWorker::moveGroup(int group, int track)
{
    if (!ensureOpen())
        return;
    if (netmd_move_group(m_dev, group, (unsigned int)track) < 0) {
        emit notification(QStringLiteral("Group move failed."), true);
        return;
    }
    emitTracks();
    emitDisc();
}

void DeviceWorker::wipe()
{
    int count = -1;

    if (!ensureOpen())
        return;
    emit busyChanged(true);
    count = netmd_wipe_disc(m_dev);
    emit busyChanged(false);
    if (count < 0) {
        emit notification(QStringLiteral("Wipe failed."), true);
    } else {
        emit notification(QStringLiteral("Deleted %1 tracks.").arg(count), false);
    }
    emitTracks();
    emitDisc();
    emitStatus();
}

namespace {
void recordProgressThunk(size_t done, size_t total, void *user)
{
    auto *worker = static_cast<DeviceWorker *>(user);
    emit worker->progressChanged(total ? (double)done / (double)total : 0.0);
}
} // namespace

void DeviceWorker::recordFile(const QString &path, const QString &title)
{
    QFile file(path);
    struct netmd_wav_info wi {};
    unsigned int track = 0;
    QByteArray data;
    int ret;

    if (!ensureOpen())
        return;
    if (!file.open(QIODevice::ReadOnly)) {
        emit notification(QStringLiteral("Cannot open the selected file."), true);
        return;
    }
    data = file.readAll();
    if (netmd_wav_info((const unsigned char *)data.constData(), (size_t)data.size(), &wi) < 0) {
        emit notification(QStringLiteral("Unsupported WAV. Need 44.1kHz 16-bit PCM or ATRAC3."), true);
        return;
    }
    emit busyChanged(true);
    emit progressChanged(0.0);
    ret = netmd_record_track_fmt_cb(m_dev,
                                    (const unsigned char *)data.constData() + wi.data_offset,
                                    wi.data_len, wi.channels_mono,
                                    title.isEmpty() ? nullptr : title.toLatin1().constData(),
                                    &track, wi.wireformat, wi.discformat,
                                    recordProgressThunk, this);
    emit busyChanged(false);
    if (ret < 0) {
        emit notification(QStringLiteral("Recording failed."), true);
        return;
    }
    emit notification(QStringLiteral("Recorded track %1.").arg(track), false);
    emitTracks();
    emitDisc();
    emitStatus();
}
