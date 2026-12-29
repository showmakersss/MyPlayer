#pragma once
#include <atomic>

class AVSync {
public:
    void setAudioClock(double Pts);
    //设置当前音频播放时间，单位为秒
    double audioClock() const;
    //获取当前音频播放时间，单位为秒
    double videoDelay(double videoPts) const;
    //计算视频延迟时间，单位为毫秒
private:
    std::atomic<double> clock_{-1.0};
    //哨兵值，代表音频时钟尚未启动
    static constexpr double CLOCK_THRESHOLD = 0.4;
    //static使用静态变量，整个类的所有对象都能使用这个静态变量
    //常量表达式，要求这个值在编译时就能确定，不能依赖运行时的值
    //丢帧阈值我们在编写程序时就已经确定了，所以可以采用这个
    //为什么不直接写一个数字，这个叫做魔法数字

};
