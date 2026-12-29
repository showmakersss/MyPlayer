#include "../core/avsync.h"
#include <QtTest>

class TstAVSync : public QObject {
    Q_OBJECT
private slots:
    void defaultClockIsNegative(){
        AVSync sync;
        QVERIFY(sync.audioClock() < 0.0);
    }

    void setAndGetClock(){
        AVSync sync;
        sync.setAudioClock(1.23);
        double clock = sync.audioClock();
        QCOMPARE(clock, 1.23);

    }

    void videoDelay_onTime(){
        AVSync sync;
        sync.setAudioClock(1.0);
        double delay = sync.videoDelay(1.0);
        QVERIFY(delay >=0.0 && delay < 1.0);
    }
    void videoDelay_videoAhead(){
        AVSync sync;
        sync.setAudioClock(1.0);
        double delay = sync.videoDelay(1.1);
        QVERIFY(delay > 90 && delay < 110);
    }   
    void videoDelay_videoBehind(){
    AVSync sync;

    sync.setAudioClock(1.0);

    double delay = sync.videoDelay(0.9);

    QCOMPARE(delay, 0.0);
}

};

QTEST_MAIN(TstAVSync)
#include "tst_avsync.moc"
