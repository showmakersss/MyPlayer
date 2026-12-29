#pragma once

#include <QObject>
#include <QTimer>
#include <QString>

#include "framequeue.h"
#include "avsync.h"
#include "demuxthread.h"
#include "videodecodethread.h"
#include "audiodecodethread.h"

extern "C"
{
#include <libavcodec/avcodec.h>
}

class VideoRenderer;
//前向声明
//编译器只需要知道它是一种类型，就可以声明一个指向它的指针
//减少头文件依赖，降低重新编译的范围

// 播放器控制器，负责组合各个组件并管理播放状态
class PlayerController : public QObject
{
    Q_OBJECT

public:
    explicit PlayerController(
        VideoRenderer* renderer,
        QObject* parent = nullptr
    );

    ~PlayerController() override;

    void open(const QString& path);

    void play();

    void pause();

    void stop();

    void seek(double seconds);

    void setVolume(float v);

    int64_t duration() const;
    
    void clearQueues();

    bool isPlaying() const
    {
        return playing_;
    }

    bool isOpened() const
    {
        return opened_;
    }

    bool isOpening() const
    {
        return static_cast<bool>(probe_);
    }

signals:
    void durationChanged(int64_t ms);

    void positionChanged(int64_t ms);

    void playingChanged(bool playing);

    void playbackFinished();

    void openResult(bool ok);

    void errorOccurred(const QString& message);

private slots:
    void onDemuxFinished();

    void updatePosition();

private:
    VideoRenderer* renderer_ = nullptr;
    //渲染器是GUI的组件，未来会放在Mainwindow的布局中
    //所以它只需要持有他的指针

    //其余组件直接作为成员对象存在

    //对象组合
    AVSync sync_;

    //C++的构造顺序按照声明顺序进行
    //析构顺序反着来
    //析构的时候先析构线程，再析构队列
    //防止先析构队列，导致线程崩溃
    //让队列的生命周期覆盖线程的生命周期

    // 三条共享队列
    FrameQueue<AVPacket*> videoPacketQ_{100};
    FrameQueue<AVPacket*> audioPacketQ_{400};
    FrameQueue<AVFrame*> videoFrameQ_{10};

    // 三个工作线程
    DemuxThread demux_;
    VideoDecodeThread videoDec_;
    AudioDecodeThread audioDec_;

    QTimer* posTimer_ = nullptr;

    bool playing_ = false;
    //因为我的play()函数只运行在
    bool opened_ = false;
    bool started_ = false;

    float volume_ = 1.0f;

    void stopAllThreads();

    using Probe = DemuxThread::ProbeResult;

    std::shared_ptr<Probe> probe_;

    void onProbeFinished(
        std::shared_ptr<Probe> result
    );

    bool initStreams();
};