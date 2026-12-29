#include "audiodecodethread.h"

extern "C" {
#include <libavutil/opt.h>
#include <libavutil/channel_layout.h>
}

AudioDecodeThread::~AudioDecodeThread(){
    stop();
    wait();
    close();
}

bool AudioDecodeThread::init(AVCodecParameters* params, AVRational timeBase, AVSync* sync){
    if(isRunning() || !params) return false;
    close();
    abort_.store(false);

    flush_.store(false);

    paused_.store(false);
    timeBase_ = timeBase;
    sync_ = sync;
    const AVCodec* codec = avcodec_find_decoder(params->codec_id);
    //传菜谱，根据解码参数确定要使用哪个解码器
    if(!codec) return false;
    codecCtx_ = avcodec_alloc_context3(codec);
    //给解码器上下文分配空间
    if(avcodec_parameters_to_context(codecCtx_, params) < 0) return false;
    if(avcodec_open2(codecCtx_, codec, nullptr) < 0) return false;

    swrCtx_ = swr_alloc();
    AVChannelLayout outChLayout = AV_CHANNEL_LAYOUT_STEREO;//定义声道布局，stereo定义的是双声道
    av_opt_set_chlayout(swrCtx_, "in_chlayout", &codecCtx_->ch_layout, 0); //设置输入声道布局
    av_opt_set_int(swrCtx_, "in_sample_rate", codecCtx_->sample_rate, 0);  //设置输入采样率
    av_opt_set_sample_fmt(swrCtx_, "in_sample_fmt", codecCtx_->sample_fmt, 0); //设置输入采样格式
    //输入参数全部由音频解码器提供

    av_opt_set_chlayout(swrCtx_, "out_chlayout", &outChLayout, 0); //设置输出声道布局----双声道
    av_opt_set_int(swrCtx_, "out_sample_rate", 44100, 0);   //设置输出采样率44100
    av_opt_set_sample_fmt(swrCtx_, "out_sample_fmt", AV_SAMPLE_FMT_S16, 0);  //设置输出采样格式S16
    if (swr_init(swrCtx_) < 0) return false; //初始化重采样器
    return true;
}

void AudioDecodeThread::stop() {
    abort_ = true;
    if (inputQueue_) inputQueue_->abort();
}

void AudioDecodeThread::flush() { flush_ = true; }

void AudioDecodeThread::setVolume(float v) { pendingVolume_.store(v); }

void AudioDecodeThread::setPaused(bool paused){
    paused_.store(paused);
}

void AudioDecodeThread::run(){
     QAudioFormat fmt;

    fmt.setSampleRate(44100);
    fmt.setChannelCount(2);
    fmt.setSampleSize(16);
    fmt.setSampleType(QAudioFormat::SignedInt);
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setCodec("audio/pcm");

    // 在工作线程中创建音频输出设备
    QAudioOutput sink(fmt);

    QIODevice* device = sink.start();
    if (!device)
        return;

    AVPacket* pkt = nullptr;
    AVFrame* frame = av_frame_alloc();
    uint8_t* outBuf = nullptr;
    int outBufSize = 0;

    while(!abort_){
        float vol = pendingVolume_.exchange(-1.f);
        if (vol >= 0.f) sink.setVolume(vol);
        //设置音量
        if (flush_.exchange(false)) {
            avcodec_flush_buffers(codecCtx_);
            swr_convert(swrCtx_, nullptr, 0, nullptr, 0); // flush swr
        }

        if (paused_.load())
        {
            if (sink.state() == QAudio::ActiveState)
            {
                sink.suspend();
            }
    
            QThread::msleep(10);

            continue;
        }
        if (sink.state() == QAudio::SuspendedState)
        {
            sink.resume();
        }

        if (!inputQueue_->trypop(pkt, 20)) continue;
        if (avcodec_send_packet(codecCtx_, pkt) < 0) {
            av_packet_free(&pkt); continue;
        }
        av_packet_free(&pkt);

        while (avcodec_receive_frame(codecCtx_, frame) == 0){
            int outSamples = av_rescale_rnd(
                swr_get_delay(swrCtx_, codecCtx_->sample_rate) + frame->nb_samples,
                44100, codecCtx_->sample_rate, AV_ROUND_UP);
            //每个声道最多可写入的采样点数
            //frame->nb_samples当前音频帧中每个声道包含的采样点数量
            //swr_get_delay(swrCtx_, codecCtx_->sample_rate)重采样转换延迟，
            //第一项是需要考虑的输入采样点数=重采样转换延迟+当前帧采样点数
            //44100输出音频帧的采样率
            //整数比例换算=axb/c
            //向上取整，得到输出采样点数，向上取整的目的：保证分配的输出空间足够
            int needed = outSamples * 2 * 2; // 需要的存储空间，双声道，S16，所以需要分别乘一个2
            if (needed > outBufSize) {
                av_free(outBuf);
                outBuf = (uint8_t*)av_malloc(needed);
                outBufSize = needed;
            }
            //如果需要的缓存空间不够，释放原来的，分配新的，并且动态分配内存，可以重复使用之前分配的内存
            //避免重复申请和释放内存
            uint8_t* out[1] = { outBuf };//分配空间
            //我们输出的是S16，所有声道都存在一块连续的内存中，所以一个数组就够了
            int n = swr_convert(swrCtx_, out, outSamples,
                                (const uint8_t**)frame->data, frame->nb_samples);
            //每个声道实际输出的采样点数量
            if (n > 0 && device)
                device->write((const char*)outBuf, n * 4);
            //把数据交给扬声器
            if (frame->pts != AV_NOPTS_VALUE) {//判断是否有有效时间戳
                double pts = frame->pts * av_q2d(timeBase_)
                           + (double)frame->nb_samples / codecCtx_->sample_rate;//计算视频开始时间和结束时间
                sync_->setAudioClock(pts);//以结束时间作为时间戳
            }
            av_frame_unref(frame);
            //解引用，准备处理下一帧数据
        }
    }
    av_frame_free(&frame);
    av_free(outBuf);
    sink.stop();//停止音频输出
    emit finished();
}

void AudioDecodeThread::close()
{
    Q_ASSERT(!isRunning());
    // 3. 停止并释放音频输出设备
    /*
    if (sink_)
    {
        sink_->stop();

        delete sink_;
        sink_ = nullptr;
    }

    // 4. 清除音频设备接口指针
    device_ = nullptr;
    */
    // 5. 释放重采样上下文
    if (swrCtx_)
    {
        swr_free(&swrCtx_);
    }

    // 6. 释放解码器上下文
    if (codecCtx_)
    {
        avcodec_free_context(&codecCtx_);
    }
    timeBase_  = {1,1};
    // 7. 解除与外部对象的关联
    inputQueue_ = nullptr;
    sync_ = nullptr;
     pendingVolume_.store(-1.0f);

}

