// src/demuxthread.h
#pragma once
#include <QThread>
#include <atomic>
#include "framequeue.h"
#include <memory>

extern "C" {
#include <libavformat/avformat.h>
}


//extern "C" 告诉C++编译器按照C语言的链接规则处理这些函数声明

class DemuxThread : public QThread {
    Q_OBJECT
public:
    ~DemuxThread() override;

    bool open(const QString& path,
              FrameQueue<AVPacket*>* videoQueue,
              FrameQueue<AVPacket*>* audioQueue);
    void stop();
    void seek(double seconds);
    int64_t duration() const { return duration_; }  // 微秒
    int videoStreamIdx() const { return videoIdx_; }
    int audioStreamIdx() const { return audioIdx_; }
    AVFormatContext* formatContext() const { return fmtCtx_; }
    void close();
    void clearQueues();

    struct ProbeResult
    {
        AVFormatContext* ctx = nullptr;

        int video = -1;

        int audio = -1;

        int error = 0;

        std::shared_ptr<std::atomic_bool> cancel =
            std::make_shared<std::atomic_bool>(false);

        ProbeResult() = default;

        ProbeResult(const ProbeResult&) = delete;

        ProbeResult& operator=(const ProbeResult&) = delete;

        ~ProbeResult()
        {
            if (ctx)
                avformat_close_input(&ctx);
        }
    };
    //保存媒体探测结果

    static void probeOpen(
    const QString& path,
    ProbeResult& result
    );

    void adopt(
    ProbeResult& result,
    FrameQueue<AVPacket*>* videoQueue,
    FrameQueue<AVPacket*>* audioQueue
    );

signals:
    void finished();
//signals不是C++的标准关键字 而是Qt框架通过moc预处理的宏
//在预处理阶段，它会被展开为普通的public：访问权限
protected:
    void run() override;
    //重写QThread的run方法，线程启动后会执行这个方法
    //run()是线程

private:
    AVFormatContext* fmtCtx_ = nullptr;
    FrameQueue<AVPacket*>* videoQueue_ = nullptr;
    FrameQueue<AVPacket*>* audioQueue_ = nullptr;
    int videoIdx_ = -1;
    int audioIdx_ = -1;
    int64_t duration_ = 0;
    std::atomic<bool> abort_{false};
    std::atomic<double> seekTarget_{-1.0};
    std::shared_ptr<std::atomic_bool> readCancel_;
    //将变量设置为private，并且提供一个public的方法，主线程只能通过这个方法，安全地写入原子变量

    void handleSeek();
};