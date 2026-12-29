#include "playercontroller.h"
#include "videorenderer.h"

#include <QDebug>

extern "C"
{
    #include <libavformat/avformat.h>
}

PlayerController::PlayerController(
    VideoRenderer* renderer,
    QObject* parent)
    : QObject(parent), renderer_(renderer){
    //调用父类构造函数，将parent作为参数直接传递进去
    posTimer_ = new QTimer(this);
    posTimer_->setInterval(100);

    connect(
        posTimer_,
        &QTimer::timeout,
        this,
        &PlayerController::updatePosition
    );

    connect(
        &demux_,
        &DemuxThread::finished,
        this,
        &PlayerController::onDemuxFinished
    );

}
//初始化构造函数
//先初始化父类成员变量，在初始化子类成员变量
//成员变量先于函数构造体初始化
//设置刷新定时器，设置信号槽，注册回调函数
//更新播放进度和时间显示
/*
void PlayerController::open(const QString& path){
    stop();
    videoPacketQ_.reset();
    audioPacketQ_.reset();
    videoFrameQ_.reset();

    sync_.setAudioClock(-1.0);

    if(!demux_.open(
        path,
        &videoPacketQ_,
        &audioPacketQ_)){
            return;
        }
    
    AVFormatContext* fmt = demux_.formatContext();

    int vi = demux_.videoStreamIdx();
    int ai = demux_.audioStreamIdx();

    if(vi < 0 && ai < 0){
        stop();
        return;
    }

    if(vi >= 0){
        AVCodecParameters* vp = 
            fmt->streams[vi]->codecpar;
        AVRational vtb = fmt->streams[vi]->time_base;
        if(!videoDec_.init(vp)){
            stop();
            return;
        }

        videoDec_.setInputQueue(&videoPacketQ_);
        videoDec_.setOutputQueue(&videoFrameQ_);
        
        renderer_->init(
            vp->width,
            vp->height,
            vtb,
            &sync_,
            &videoFrameQ_
        );
    }

    if(ai >= 0){
        AVCodecParameters* ap = 
            fmt->streams[ai]->codecpar;
        AVRational atb = fmt->streams[ai]->time_base;
        if(!audioDec_.init(ap, atb, &sync_)){
            stop();
            return;
        }

        audioDec_.setInputQueue(&audioPacketQ_);
        audioDec_.setVolume(volume_);
    }

    opened_ = true;

    emit durationChanged(duration());

    return;
}
*/

void PlayerController::open(const QString& path)
{
    // 停止旧文件，并取消之前的打开请求
    stop();

    // 创建本次探测结果对象
    auto result = std::make_shared<Probe>();

    probe_ = result;

    // 创建临时工作线程
    QThread* worker = QThread::create(
        [path, result]()
        {
            DemuxThread::probeOpen(
                path,
                *result
            );
        }
    );
    //工作线程不依赖主线程的生命周期
    //即使播放器已经销毁，后台线程也能正常工作，不产生悬空指针

    // 探测完成后回到控制器所在的主线程
    connect(
        worker,
        &QThread::finished,

        this,

        [this, result]()
        {
            onProbeFinished(result);
        },

        Qt::QueuedConnection
        //避免后台线程直接操控GUI控件
    );

    // 工作线程结束后回收线程对象
    connect(
        worker,
        &QThread::finished,

        worker,
        &QObject::deleteLater
    );

    worker->start();
}

void PlayerController::play(){
    if(playing_ || !opened_) return;

    if (demux_.audioStreamIdx() >= 0)
        audioDec_.setPaused(false);

    if(!started_){
        if(demux_.videoStreamIdx()>=0)
            videoDec_.start();
        if(demux_.audioStreamIdx()>=0)
            audioDec_.start();

        demux_.start();

        started_ = true;
    }

    if(demux_.videoStreamIdx() >= 0){
        renderer_->startRendering();
    }

    posTimer_->start();
    playing_ = true;

    emit playingChanged(true);
}

void PlayerController::pause(){
    if(!playing_) return;
    playing_ = false;
    posTimer_->stop();
    renderer_->stopRendering();
    if(demux_.audioStreamIdx() >= 0){
        audioDec_.setPaused(true);
    }
    emit playingChanged(false);
}
//利用背压（下层消费者停止消费，上游生产者停止生产）
//停止渲染后，视频帧队列填满，视频包队列填满，解复用线程阻塞在push
//有界阻塞队列带来的效果

void PlayerController::stop()
{
    bool wasPlaying = playing_;

    // 1. 停止播放状态
    playing_ = false;

    // 2. 停止进度定时器
    posTimer_->stop();

    // 3. 停止视频渲染
    if (renderer_)
        renderer_->stopRendering();

    // 4. 通知并等待工作线程退出
    stopAllThreads();

    // 5. 清理队列中的残留数据
    clearQueues();

    // 6. 关闭各个组件
    videoDec_.close();
    audioDec_.close();
    demux_.close();

    // 7. 重置音频时钟
    sync_.setAudioClock(-1.0);

    // 8. 重置播放器状态
    opened_ = false;
    started_ = false;

    // 9. 通知 UI
    if (wasPlaying)
        emit playingChanged(false);
}
//先析构后创建的，保证所依赖的队列仍然存在

void PlayerController::seek(double seconds){
    if(!opened_ || seconds < 0.0) return;

    sync_.setAudioClock(seconds);
    renderer_->flushPendingFrame();

    demux_.seek(seconds);

    videoPacketQ_.clearWith([](AVPacket* p)
    {
        av_packet_free(&p);
    });
    audioPacketQ_.clearWith([](AVPacket* p){
        av_packet_free(&p);
    });

    if (demux_.videoStreamIdx() >= 0)
        videoDec_.flush();

    if (demux_.audioStreamIdx() >= 0)
        audioDec_.flush();

    if(!playing_){
        emit positionChanged(
            static_cast<int64_t>(seconds * 1000)
        );

        QTimer::singleShot(
            200,
            renderer_,
            &VideoRenderer::renderOneFrame
        );
    }
}


void PlayerController::setVolume(float v)
{
    volume_ = qBound(0.0f, v, 1.0f);

    audioDec_.setVolume(volume_);
}


int64_t PlayerController::duration() const
{
    if (demux_.duration() <= 0)
        return 0;

    return demux_.duration() / 1000;
}

void PlayerController::updatePosition()
{
    double clock = sync_.audioClock();

    if (clock < 0.0)
        return;

    int64_t ms =
        static_cast<int64_t>(clock * 1000.0);

    emit positionChanged(ms);
}

void PlayerController::onDemuxFinished()
{
    QTimer::singleShot(500, this, [this]
    {
        emit playbackFinished();
    });
}

void PlayerController::clearQueues()
{
    videoPacketQ_.clearWith([](AVPacket* p)
    {
        av_packet_free(&p);
    });

    audioPacketQ_.clearWith([](AVPacket* p)
    {
        av_packet_free(&p);
    });

    videoFrameQ_.clearWith([](AVFrame* f)
    {
        av_frame_free(&f);
    });
}

PlayerController::~PlayerController()
{
    stop();
}

void PlayerController::stopAllThreads()
{
    // 第一步，通知所有工作线程退出
    demux_.stop();

    videoDec_.stop();

    audioDec_.stop();

    // 第二步，等待所有线程退出
    demux_.wait();

    videoDec_.wait();

    audioDec_.wait();
}

//接收异步结果
void PlayerController::onProbeFinished(
    std::shared_ptr<Probe> result)
{
    // 本次结果已经过期
    if (result != probe_)
        return;

    // 清除正在打开的状态
    probe_.reset();
    //避免旧的请求覆盖新的请求
    // 媒体探测失败
    if (result->error < 0)
    {
        qWarning() << "媒体打开失败"
                   << result->error;

        emit openResult(false);

        return;
    }

    // 恢复队列
    videoPacketQ_.reset();
    audioPacketQ_.reset();
    videoFrameQ_.reset();

    // 接管媒体文件上下文
    demux_.adopt(
        *result,
        &videoPacketQ_,
        &audioPacketQ_
    );

    // 初始化播放器组件
    bool ok = initStreams();

    emit openResult(ok);
}

//初始化音视频组件
bool PlayerController::initStreams()
{
    AVFormatContext* fmt =
        demux_.formatContext();

    int vi = demux_.videoStreamIdx();

    int ai = demux_.audioStreamIdx();

    if (!fmt || (vi < 0 && ai < 0))
    {
        stop();
        return false;
    }

    if (vi >= 0)
    {
        AVCodecParameters* vp =
            fmt->streams[vi]->codecpar;

        AVRational vtb =
            fmt->streams[vi]->time_base;

        if (!videoDec_.init(vp))
        {
            stop();
            return false;
        }

        videoDec_.setInputQueue(
            &videoPacketQ_
        );

        videoDec_.setOutputQueue(
            &videoFrameQ_
        );

        renderer_->init(
            vp->width,
            vp->height,
            vtb,
            &sync_,
            &videoFrameQ_
        );
    }

    if (ai >= 0)
    {
        AVCodecParameters* ap =
            fmt->streams[ai]->codecpar;

        AVRational atb =
            fmt->streams[ai]->time_base;

        if (!audioDec_.init(
                ap,
                atb,
                &sync_))
        {
            stop();
            return false;
        }

        audioDec_.setInputQueue(
            &audioPacketQ_
        );

        audioDec_.setVolume(volume_);
    }

    opened_ = true;

    emit durationChanged(duration());

    return true;
}