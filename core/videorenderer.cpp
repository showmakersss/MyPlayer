#include "videorenderer.h"
#include <QLoggingCategory>
#include <QPainter>
#include <QThread>
#include <QDateTime>

VideoRenderer::VideoRenderer(QWidget* parent) : QWidget(parent) {
    //告诉Qt当前控件将在绘制过程中覆盖整个需要刷新的区域
    setAttribute(Qt::WA_OpaquePaintEvent);
    setStyleSheet("background: black;");
    //创建定时器，设置定时器刷新频率
    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(1);
    //定时器的作用：只负责检查是否到了下一帧的显示时间
    connect(timer_, &QTimer::timeout, this, &VideoRenderer::onTimer);
    //信号与槽
    //信号发送者，发送的信号
    //信号接收者，接收的信号
}

VideoRenderer::~VideoRenderer(){
    stopRendering();
    if(swsCtx_) sws_freeContext(swsCtx_);
}

void VideoRenderer::init(int width, int height, AVRational timeBase,
              AVSync* sync, FrameQueue<AVFrame*>* frameQueue){
    stopRendering();//避免切换视频时仍然持有上一个视频的pendingFrame_
    srcW_ = width;
    srcH_ = height;
    timeBase_ = timeBase;
    sync_ = sync;
    frameQueue_ = frameQueue;
    //转换上下文，将YUV420--》RGB32
    currentFrame_ = QImage(width, height, QImage::Format_RGB32);
    currentFrame_.fill(Qt::black);

}

void VideoRenderer::flushPendingFrame(){
    if(pendingFrame_){
        av_frame_free(&pendingFrame_);
    }
    if(frameQueue_){
        frameQueue_->clearWith([](AVFrame* p){
            av_frame_free(&p);
        });
    }
}

void VideoRenderer::startRendering() { timer_->start(); }//启动定时器
void VideoRenderer::stopRendering() { 
    timer_->stop(); 
    if (pendingFrame_){
        av_frame_free(&pendingFrame_);
    }}//定时器停止工作

void VideoRenderer::onTimer(){
    if(!frameQueue_ || currentFrame_.isNull()){
        return;
    }
    //卫语句，典型的防御性编程
    AVFrame* frame = pendingFrame_;
    pendingFrame_ = nullptr;
    if(frame == nullptr){
        if(!frameQueue_->trypop(frame, 0) || !frame) return;
    }

    //等待音频始终初始化
    //先从暂存获取视频帧，如果没有的话，从视频帧队列中获取
    if(frame->pts != AV_NOPTS_VALUE && sync_)
    {
        double pts = frame->pts * av_q2d(timeBase_);
        double audioClock = sync_->audioClock();
        if (audioClock < 0.0) {
            pendingFrame_ = frame;
            return;
        }
        if(audioClock >= 0.0){
            double diff = pts - audioClock;

            if(diff < -0.4){
                av_frame_free(&frame);
                return;
            }
            if(diff > 0.0){
                pendingFrame_ = frame;
                return;
            }
        }
    }
    //如果还没有到他的显示时间，就退出循环，等待下一次检测

    swsCtx_ = sws_getCachedContext(
    swsCtx_,
    frame->width,
    frame->height,
    static_cast<AVPixelFormat>(frame->format),

    currentFrame_.width(),
    currentFrame_.height(),
    AV_PIX_FMT_RGB32,

    SWS_BILINEAR,
    nullptr,
    nullptr,
    nullptr
    );
    //根据实际像素创建或者复用转换上下文
    if (!swsCtx_) {
        av_frame_free(&frame);
        return;
    }

    uint8_t* dst[4] = {
    currentFrame_.bits(),
    nullptr,
    nullptr,
    nullptr
    };
    int dstStride[4] = {
    currentFrame_.bytesPerLine(),
    0,
    0,
    0
    };

    //获取目标图像每一行占用的字节数
    //不能直接乘以4，因为每行末尾可能存在额外填充的字节
    
    int rows = sws_scale(
        swsCtx_,//图像转换上下文
        frame->data,//输入图像各个平面的起始地址
        frame->linesize,//输入图像各个平面的行步长
        0,//从输入图像第0行开始转换
        srcH_,//本次转换的输入图像行数
        dst,//输出图像的起始地址数组
        dstStride//输出图像的行步长数组
    );

    av_frame_free(&frame);//主线程中释放

    if(rows == currentFrame_.height()){
        update();
    }
    //如果输出图像的行数=输入图像的高度，就发送更新命令宣布更新画面
    //update:是Qt中Qwidget提供的成员函数，用来请求重新绘制窗口
}

void VideoRenderer::paintEvent(QPaintEvent* event){
    QPainter p(this);

    p.fillRect(rect(), Qt::black);

    if(currentFrame_.isNull() || srcW_ <= 0 || srcH_ <= 0){
        return;
    }

    QRect r = rect();

    double aspect = static_cast<double>(srcW_)/srcH_;
    int w = r.width();

    int h = static_cast<int>(w/aspect);
    if(h > r.height()){
        h = r.height();
        w = static_cast<int>(h * aspect);
    }
    
    int x = (r.width() - w) / 2;
    int y = (r.height() - h) / 2;

    p.drawImage(
        QRect(x,y,w,h),
        currentFrame_
    );
}

void VideoRenderer::renderOneFrame()
{
    onTimer();
}
//暂停状态下拖动后，主动执行一次渲染检查


