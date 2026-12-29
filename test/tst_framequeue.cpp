#include <QtTest>
#include <QQueue>
#include "../core/framequeue.h"
#include <QThread>

class TstFrameQueue : public QObject {
    Q_OBJECT
private slots:
    void pushPop_singleThread() {
       FrameQueue<int> queue(5);
       queue.push(1);
       int value = -1;
       QVERIFY(queue.trypop(value, 1000));
       QCOMPARE(value,1);
    }

    void tryPop_returnsFlase_whenEmpty() {
        FrameQueue<int> queue(5);
        int value = -1;
        QVERIFY(!queue.trypop(value, 50));
    }

    void blocksAt_maxSize() {
        FrameQueue<int> queue(2);
        queue.push(1);
        queue.push(2);
        std::atomic<bool> pushed{false};
        QThread* thread = QThread::create([&]{
            queue.push(3);
            pushed = true;
        });
        thread->start();
        QThread::msleep(50);
        QVERIFY(!pushed);
        int val = -1;
        queue.trypop(val, 100);
        QThread::msleep(50);
        QVERIFY(pushed);
        thread->wait();
        delete thread;
    }

    void abort_unblocks_pop(){
        FrameQueue<int> queue(2);
        std::atomic<bool> popped{false};
        QThread* t=QThread::create([&]{
            int val = -1;
            queue.trypop(val, 1000);
            popped = true;
        });
        t->start();
        QThread::msleep(50);
        queue.abort();
        t->wait(500);
        QVERIFY(popped);
        delete t;
    }

    void abort_unblocks_push() {
        FrameQueue<int> queue(2);
        queue.push(1);
        queue.push(2);
        std::atomic<bool> pushed{false};
        QThread* t=QThread::create([&]{
            queue.push(3);
            pushed = true;
        });
        t->start();
        QThread::msleep(50);
        queue.abort();
        t->wait(500);
        QVERIFY(pushed);
        delete t;
    }

    void size_and_clear() {
        FrameQueue<int> queue(5);
        queue.push(1);
        queue.push(2);
        QCOMPARE(queue.size(), 2);
        queue.clear();
        QCOMPARE(queue.size(), 0);
    }

    void reset_allowsReuse() {
        FrameQueue<int> queue(2);
        queue.push(1);
        queue.abort();
        queue.reset();
        queue.push(2);
        int val = -1;
        QVERIFY(queue.trypop(val, 100));
        QCOMPARE(val, 2);
    }
};

QTEST_MAIN(TstFrameQueue)
#include "tst_framequeue.moc"