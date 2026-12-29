#include <QtTest>
#include <QQueue>
// 基础测试类
class TestBasic : public QObject
{
    Q_OBJECT
    //启用Qt元对象机制
private slots:
    //声明供TEST发现的测试函数
    // 测试基本运算
    void testAddition()
    {
        QCOMPARE(1 + 1, 2);
    }

    // 测试队列的先进先出特性
    void testQueue()
    {
        QQueue<int> queue;

        queue.enqueue(10);
        queue.enqueue(20);
        queue.enqueue(30);

        QCOMPARE(queue.size(), 3);

        QCOMPARE(queue.dequeue(), 10);
        QCOMPARE(queue.dequeue(), 20);
        QCOMPARE(queue.dequeue(), 30);

        QVERIFY(queue.isEmpty());
    }
};

// 自动生成测试程序的 main 函数
QTEST_APPLESS_MAIN(TestBasic)

#include "tst_basic.moc"