#include "videodecodethread.h"

extern "C" {
#include <libavutil/avutil.h>
}

VideoDecodeThread::~VideoDecodeThread(){
    stop();
    wait();
    close();
}

bool VideoDecodeThread::init(AVCodecParameters* params){
    if (isRunning() || !params)
        return false;

    close();
    abort_.store(false);
    flush_.store(false);
    const AVCodec* codec = avcodec_find_decoder(params->codec_id);
    //找到解码器实例，确定我要使用哪种解码器，相当于是菜谱
    if(!codec) return false;
    codecCtx_ = avcodec_alloc_context3(codec);
    if(!codecCtx_) return false;
    //根据我要使用哪个解码器，给我的解码器上下文分配空间
    if(avcodec_parameters_to_context(codecCtx_, params) < 0) return false;
    return avcodec_open2(codecCtx_, codec, nullptr) >= 0;
    //打开要初始化的解码器上下文，要打开的具体编码器实例，一般普需要额外配置时传入nullptr
}

void VideoDecodeThread::stop(){
    abort_ = true;
    //设置中止标志位，通知解码器的主线程循环终止
    if(inputQueue_) inputQueue_->abort();
    if(outputQueue_) outputQueue_->abort();
    //如果线程阻塞在队列的读写上，主动打破他们的阻塞状态，避免线程永远卡在队列操作上
}

void VideoDecodeThread::flush() {flush_ = true;}

int VideoDecodeThread::width() const {return codecCtx_ ? codecCtx_->width : 0;}
int VideoDecodeThread::height() const {return codecCtx_ ? codecCtx_->height : 0;}
AVRational VideoDecodeThread::timeBase() const {return timeBase_;}

void VideoDecodeThread::run() {
    AVPacket* pkt = nullptr;
    AVFrame* frame = av_frame_alloc();
    while(!abort_){
        if(flush_.exchange(false)){
        avcodec_flush_buffers(codecCtx_);
        outputQueue_->clearWith([](AVFrame* f)
        {
            av_frame_free(&f);
        });
        }
        if(!inputQueue_->trypop(pkt, 20)) continue;
        if(avcodec_send_packet(codecCtx_, pkt)<0){
            av_packet_free(&pkt);
            continue;
        }
        av_packet_free(&pkt);
        while(avcodec_receive_frame(codecCtx_, frame) == 0){
            AVFrame* out = av_frame_clone(frame);
            //浅拷贝，共享底层像素数据，引用计数加一，
            //放进队列的帧和循环复用的frame实现对象生命周期解耦
            outputQueue_->push(out);
            av_frame_unref(frame);
            //解耦方便下次使用，避免内存泄漏
        }
    }
    av_frame_free(&frame);
    emit finished();
    
}

void VideoDecodeThread::close()
{
     Q_ASSERT(!isRunning());
    if (codecCtx_)
        avcodec_free_context(&codecCtx_);
    inputQueue_ = nullptr;
    outputQueue_ = nullptr;

    timeBase_ = {1, 1};
}