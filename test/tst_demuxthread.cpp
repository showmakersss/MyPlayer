// tests/tst_demuxthread.cpp
#include <QtTest>
#include "demuxthread.h"
#include "framequeue.h"

extern "C" {
#include <libavcodec/avcodec.h>
}

class TstDemuxThread : public QObject {
    Q_OBJECT
private slots:
    void open_validFile_returnsTrue() {
        FrameQueue<AVPacket*> vq(50), aq(200);
        DemuxThread dt;
        QVERIFY(dt.open("test/data/sample.mp4", &vq, &aq));
        QVERIFY(dt.duration() > 0);
        dt.stop();
    }

    void open_invalidFile_returnsFalse() {
        FrameQueue<AVPacket*> vq(50), aq(200);
        DemuxThread dt;
        QVERIFY(!dt.open("nonexistent.mp4", &vq, &aq));
    }

    void run_populatesQueues() {
        FrameQueue<AVPacket*> vq(50), aq(200);
        DemuxThread dt;
        QVERIFY(dt.open("test/data/sample.mp4", &vq, &aq));
        dt.start();
        QThread::msleep(300);
        QVERIFY(vq.size() > 0);
        QVERIFY(aq.size() > 0);
        dt.stop();
        dt.wait(2000);
        // 清理队列中的包
        AVPacket* pkt;
        while (vq.trypop(pkt, 0)) av_packet_free(&pkt);
        while (aq.trypop(pkt, 0)) av_packet_free(&pkt);
    }
};

QTEST_MAIN(TstDemuxThread)
#include "tst_demuxthread.moc"