// src/videodecodethread.h
#pragma once
#include <QThread>
#include <atomic>
#include "framequeue.h"

extern "C" {
#include <libavcodec/avcodec.h>
}
//告诉C++编译器按照C语言的链接规则区处理这些函数声明
class VideoDecodeThread : public QThread {
    Q_OBJECT
public:
    ~VideoDecodeThread() override;

    // 调用前需先 open()
    bool init(AVCodecParameters* params);
    void stop();
    void flush(); // Seek 后调用
    void close();

    void setInputQueue(FrameQueue<AVPacket*>* q)  { inputQueue_  = q; }
    void setOutputQueue(FrameQueue<AVFrame*>* q)  { outputQueue_ = q; }


    int width()  const;
    int height() const;
    AVRational timeBase() const;

signals:
    void finished();

protected:
    void run() override;

private:
    AVCodecContext* codecCtx_ = nullptr;
    FrameQueue<AVPacket*>* inputQueue_ = nullptr;
    FrameQueue<AVFrame*>* outputQueue_ = nullptr;
    std::atomic<bool> abort_{false};
    std::atomic<bool> flush_{false};
    AVRational timeBase_{1, 1};
};