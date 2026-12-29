#pragma once

#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
//这种叫做泛型编程：算法逻辑不变，数据类型可变
//实现了C++中编译器多态，也就是静态堕胎的核心手段
//编译器在编译期将T替换成具体的类型，生成对应的代码，在编译器确定调用哪个版本
//零运行时开销，直接调用
//编译器检查，类型不匹配直接报错
//虚函数：运行时通过虚函数表动态查找，有间接跳转的开销，无法内联，运行时才能发现类型问题。
//- 虚函数并非无法内联。编译器可以通过去虚拟化（Devirtualization）确定实际调用目标，并进行内联优化。
//虚函数同样具有编译期类型检查。运行时决定的是具体执行哪个重写版本。
//只有一份代码，通过虚函数表实现多态，运行时开销大，通过基类指针实现调用
template<typename T>
class FrameQueue
{
public:
    explicit FrameQueue(int maxSize)
        : maxSize_(maxSize)
    {
    }

    bool push(T item){
        std::unique_lock<std::mutex> lock(mutex_);
        notFull_.wait(lock, [this] {return aborted_ || queue_.size() < maxSize_;});//两种唤醒条件
        //if(!aborted_ && )
        //释放锁，挂起线程，等待notify
        //被唤醒后重新加锁，是这个流程
        if(aborted_){
            return false;
        }
        queue_.push(item);
        notEmpty_.notify_one();
        return true;
    }

    bool trypop(T &out, int timeoutMs){
        std::unique_lock<std::mutex> lock(mutex_);
        bool success = notEmpty_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] {return aborted_ || !queue_.empty();});
        if(!success || aborted_){
            return false;
        }
        //首先判断是否唤醒，唤醒的判断方式有两种，一种是中止唤醒，一种是有数据也会唤醒
        //这个if判断是为了防止中止唤醒的线程继续执行下面的代码，同时如果超时没有数据也不执行下面的代码
        out = std::move(queue_.front());
        queue_.pop();
        notFull_.notify_one();//通知生产者
        return true;
    }

    int size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }
    //修饰的是成员函数本身，承诺不修改对象状态
    //const int size()修饰的是返回值，承诺返回值不修改sl

    void clear(){
        std::lock_guard<std::mutex> lock(mutex_);
        while(!queue_.empty()){
            queue_.pop();
        }
        notFull_.notify_all();//通知生产者
    }
/*
    通知正在等待的线程停止等待
    并阻止后续正常的队列操作
    处于阻塞状态的线程不会主动检查变量是否发生了变化
*/
    void abort(){
        std::lock_guard<std::mutex> lock(mutex_);
        aborted_.store(true);//将队列标记为中止状态
        notEmpty_.notify_all();//唤醒所有因为队列而空的等待者
        notFull_.notify_all();//唤醒所有因为队列已满而等待的等待者
    }
    /*
    重置队列，让队列恢复到初始状态，以便重新使用
    让一个已经被中止的队列恢复到可以正常工作的状态
    */
    void reset(){
        std::lock_guard<std::mutex> lock(mutex_);
        aborted_ = false;
        while(!queue_.empty()){
            queue_.pop();
        }
        notFull_.notify_all();
    }

    template<typename Deleter>
    void clearWith(Deleter deleter)
    {
        std::queue<T> oldQueue;

        {
            std::lock_guard<std::mutex> lock(mutex_);

            oldQueue.swap(queue_);
        }
        //控制对象生命周期
        //互斥锁的生命周期持续到这个作用域结束
        //采用swap，在清理旧数据时不会占用着锁，提高效率
        //尽可能缩小临界区，不要在持有互斥锁时执行未知的外部回调函数。

        notFull_.notify_all();

        while (!oldQueue.empty())
        {
            T item = std::move(oldQueue.front());

            oldQueue.pop();

            deleter(item);
        }
    }
    //Deleter 可调用对象，我们希望这个类型的对象能够像函数一样被调用
    //泛型编程的优势：数据类型可以发生变化，数据的处理方式也可以发生变化
    //队列的清理逻辑保持不变


private:
    std::queue<T> queue_;           // 存储数据
    mutable std::mutex mutex_;      // 互斥锁
    std::condition_variable notEmpty_;   // 队列非空条件
    std::condition_variable notFull_;    // 队列未满条件

    int maxSize_;               // 最大容量
    std::atomic<bool> aborted_ = false;      // 中止标志
};
