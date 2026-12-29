// src/audiodecodethread.h
#pragma once
#include <QThread>
#include <QAudioOutput>
#include <QAudioFormat>
#include <atomic>
#include "framequeue.h"
#include "avsync.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}

class AudioDecodeThread : public QThread {
    Q_OBJECT
public:
    ~AudioDecodeThread() override;

    bool init(AVCodecParameters* params, AVRational timeBase, AVSync* sync);
    void stop();
    void flush();
    void close();

    void setVolume(float v);  // 0.0–1.0
    void setPaused(bool paused);
    void setInputQueue(FrameQueue<AVPacket*>* q) { inputQueue_ = q; }

signals:
    void finished();

protected:
    void run() override;

private:
    AVCodecContext* codecCtx_ = nullptr;
    SwrContext* swrCtx_ = nullptr;
    //QAudioOutput* sink_ = nullptr;
    //QIODevice* device_ = nullptr;
    AVSync* sync_ = nullptr;
    AVRational timeBase_{1, 1};
    FrameQueue<AVPacket*>* inputQueue_ = nullptr;
    std::atomic<bool> abort_{false};
    std::atomic<bool> flush_{false};
    std::atomic<float> pendingVolume_{-1.f};
    std::atomic<bool> paused_ = false;
};