#include "demuxthread.h"

extern "C" {
#include <libavutil/avutil.h>
}

DemuxThread::~DemuxThread() {
    stop();
    //发出终止信号，告诉run()方法退出循环
    //唤醒阻塞队列，防止线程陷入死锁，使其能够顺利检查到abort_标志并退出循环，防止线程陷入死锁
    wait();
    //阻塞主线程，等待后台的run()方法执行完毕后再继续执行主线程的代码
    //防止在运行run()方法时，主线程已经析构了DemuxThread对象，从而导致访问已释放的内存
    close();
    //关闭输入文件，释放AVFormatContext结构体占用的内存
    //没有释放什么？
    //没有释放音视频队列，因为音视频队列是从外部输入的，解复用只有使用权，没有所有权，他们的生命周期应该由创建他们的地方负责
    //没有清空队列中残留的数据包，因为解复用线程只是负责读取数据包并放入队列中，队列的清空应该由使用队列的地方负责
}
//path是多媒体数据源的地址
bool DemuxThread::open(
    const QString& path,
    FrameQueue<AVPacket*>* videoQueue,
    FrameQueue<AVPacket*>* audioQueue)
{

    if (isRunning())
        return false;
    close();
    abort_.store(false);
    //如果初始化中发生错误，及时调用close清理已经分配好的资源

    ProbeResult result;

    probeOpen(path, result);

    if (result.error < 0)
        return false;

    adopt(
        result,
        videoQueue,
        audioQueue
    );

    return true;
}

void DemuxThread::stop() {
    abort_.store(true);
    if (readCancel_)
        readCancel_->store(true);
    //设置中止标志，告诉run()方法退出循环
    if(videoQueue_) videoQueue_->abort();
    if(audioQueue_) audioQueue_->abort();
    //唤醒阻塞队列，防止线程陷入死锁，使其能够顺利检查到abort_标志并退出循环，防止线程陷入死锁
}
//异步seek架构：主线程只负责下达拖动时间条的指令，不负责执行指令，也不等待指令执行完毕
//主线程通过原子操作，安全地将目标时间写入共享变量，完全不需要加锁，也不阻塞UI
void DemuxThread::seek(double seconds) {
    seekTarget_.store(seconds,std::memory_order_relaxed);
    //设置seek目标时间，告诉run()方法执行seek操作
}
//改变媒体文件的当前读取位置，实现音视频的跳转或快进/快退功能
//绝对安全，交给run函数单线程处理，UI发指令，后台干活
//使用原子操作相比于使用互斥锁：能够得到极致的性能，并且无内核态切换开销，彻底杜绝死锁风险
//利用CPU的缓存锁定机制，保证读-改-写的不可分割性，整个过程完全在用户态执行，线程不会挂起
//互斥锁设计用户态与内核态的切换以及现成的上下文切换，开销极大

void DemuxThread::handleSeek(){
    double target = seekTarget_.exchange(-1.0,std::memory_order_relaxed);
    if(target < 0.0) return;
    int64_t ts = (int64_t) (target * AV_TIME_BASE);
    av_seek_frame(fmtCtx_, -1, ts, AVSEEK_FLAG_BACKWARD);
    videoQueue_->clearWith([](AVPacket* p)
    {
        av_packet_free(&p);
    });
    audioQueue_->clearWith([](AVPacket* p)
    {
        av_packet_free(&p);
    });
}

void DemuxThread::run(){
    AVPacket* pkt = av_packet_alloc();
    while(!abort_){
        handleSeek();
        int ret = av_read_frame(fmtCtx_, pkt);//从fmtCtx中读取下一压缩数据包，并将其填充到刚才复用的pkt中
        if(ret < 0) break;//如果小于0，说明文件读完或者发生错误，直接break
        if(pkt->stream_index == videoIdx_){
            AVPacket* p = av_packet_clone(pkt);
            //pkt是一个复用变量，下一次循环会覆盖他的内容
            videoQueue_->push(p);
        }
        if(pkt->stream_index == audioIdx_){
            AVPacket* p = av_packet_clone(pkt);
            audioQueue_->push(p);
        }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    emit finished();
}

void DemuxThread::close()
{
    Q_ASSERT(!isRunning());
    //debug模式下检查线程是否还在运行
    if (fmtCtx_)
        avformat_close_input(&fmtCtx_);

    readCancel_.reset();
    //先释放资源的使用者
    //再释放被依赖的资源

    videoIdx_ = -1;
    audioIdx_ = -1;

    duration_ = 0;

    videoQueue_ = nullptr;
    audioQueue_ = nullptr;
    seekTarget_.store(-1.0);
}

void DemuxThread::probeOpen(
    const QString& path,
    ProbeResult& r)
{
    // 分配媒体上下文
    r.ctx = avformat_alloc_context();

    if (!r.ctx)
    {
        r.error = AVERROR(ENOMEM);
        return;
    }

    // 设置 FFmpeg 中断回调
    r.ctx->interrupt_callback = {
        [](void* opaque) -> int
        {
            auto* flag =
                static_cast<std::atomic_bool*>(opaque);

            return flag->load() ? 1 : 0;
        },

        r.cancel.get()
    };

    // 打开媒体文件
    r.error = avformat_open_input(
        &r.ctx,
        path.toUtf8().constData(),
        nullptr,
        nullptr
    );

    if (r.error < 0)
        return;

    // 探测流信息
    r.error = avformat_find_stream_info(
        r.ctx,
        nullptr
    );
    

    if (r.error < 0)
        return;

    // 查找视频流
    r.video = av_find_best_stream(
        r.ctx,
        AVMEDIA_TYPE_VIDEO,
        -1,
        -1,
        nullptr,
        0
    );
    //ffmpeg自动帮我查找视频流和音频流

    // 查找音频流
    r.audio = av_find_best_stream(
        r.ctx,
        AVMEDIA_TYPE_AUDIO,
        -1,
        -1,
        nullptr,
        0
    );

    if (r.video < 0 && r.audio < 0)
    {
        r.error = AVERROR_STREAM_NOT_FOUND;
    }
}

void DemuxThread::adopt(
    ProbeResult& r,
    FrameQueue<AVPacket*>* videoQueue,
    FrameQueue<AVPacket*>* audioQueue)
{
    // 要求旧解复用线程已经退出
    close();

    readCancel_ = r.cancel;
    //确保取消标志的生命周期覆盖整个AVFormatContext的使用过程

    fmtCtx_ = std::exchange(r.ctx, nullptr);
    //资源所有权转移，有点类似移动语义
    //相比于移动语义，exchange能够自动将指针置空
    //std::move还需要手动操作

    videoIdx_ = r.video;

    audioIdx_ = r.audio;

    duration_ = fmtCtx_->duration;

    videoQueue_ = videoQueue;

    audioQueue_ = audioQueue;

    abort_.store(false);

    seekTarget_.store(-1.0);
}
