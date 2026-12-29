#include "avsync.h"

void AVSync::setAudioClock(double Pts) {
    clock_.store(Pts, std::memory_order_relaxed);
}
//宽松内存序
//首先我没有同步需求，容忍旧值，同时拥有极致的性能
//无锁并发编程，使用原子操作，避免锁的开销，同时通过memory_order_relaxed来降低内存屏障的开销，提升性能

double AVSync::audioClock() const {
    return clock_.load(std::memory_order_relaxed);
}
//保证原子，放弃顺序
//视频线程如果去读取，可能会产生数据撕裂
//剥离了昂贵的同步指令，让视频线程能以极低的性能开销，高频次的去读取音频时间戳，保证视频线程的流畅性

//我们容忍延迟，这里设置了阈值0.4，因此我们的音视频同步允许这个几十毫秒的误差
//同时我们的视频线程读取这个操作，仅仅只是为了做一个判断，不需要通过这个时钟去出发其他的复杂操作
//它让视频线程能以最快的速度、毫无负担地读取音频时钟的当前值，既保证了数据不会读废（原子性），
//又避免了多线程同步带来的性能损耗（放弃顺序）。这是并发编程中非常高级且实用的技巧！

double AVSync::videoDelay(double videoPts) const {
    double audioPts = audioClock();
    if (audioPts < 0) {
        return 0.0;
    }
    double diff = videoPts - audioPts;
    if(diff < -CLOCK_THRESHOLD) return 0.0;
    if(diff < 0.0) return 0.0;
    return diff * 1000.0;
}