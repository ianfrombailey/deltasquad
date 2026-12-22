#ifdef PORT_FFMPEG
#include "AvMovie.h"

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cstring>
#include <deque>
#include <utility>

namespace {

// the sound the game's mixer takes from a movie
constexpr int MovieRate = 44100;
// a movie played without its sound would otherwise queue every sound packet in the file
constexpr size_t MaxQueuedPackets = 4000;

struct FPicture
{
    std::vector<uint8_t> Plane[3];
    int Stride[3] = {};
};

} // namespace

struct FAvMovie::FImpl
{
    AVFormatContext* Format = nullptr;
    AVCodecContext* Video = nullptr;
    AVCodecContext* Audio = nullptr;
    int VideoStream = -1;
    int AudioStream = -1;
    SwsContext* Scaler = nullptr;
    SwrContext* Resampler = nullptr;
    AVFrame* VideoFrame = nullptr;
    AVFrame* AudioFrame = nullptr;
    // packets read while looking for the other stream's
    std::deque<AVPacket*> VideoQueue;
    std::deque<AVPacket*> AudioQueue;
    bool bDemuxEnded = false;
    bool bVideoFlushed = false;
    bool bAudioFlushed = false;
    int Width = 0;
    int Height = 0;
    double VideoStart = 0.0;
    double FrameDuration = 1.0 / 30.0;
    double LastTime = 0.0;
    FPicture Current;
    FPicture Pending;
    bool bHasPending = false;
    double PendingTime = -1.0;

    ~FImpl() { Release(); }

    static void FreeQueue(std::deque<AVPacket*>& Queue)
    {
        for (AVPacket* Packet : Queue)
            av_packet_free(&Packet);
        Queue.clear();
    }

    void Release()
    {
        FreeQueue(VideoQueue);
        FreeQueue(AudioQueue);
        if (Scaler)
            sws_freeContext(Scaler);
        Scaler = nullptr;
        if (Resampler)
            swr_free(&Resampler);
        if (VideoFrame)
            av_frame_free(&VideoFrame);
        if (AudioFrame)
            av_frame_free(&AudioFrame);
        if (Video)
            avcodec_free_context(&Video);
        if (Audio)
            avcodec_free_context(&Audio);
        if (Format)
            avformat_close_input(&Format);
        VideoStream = AudioStream = -1;
        bDemuxEnded = bVideoFlushed = bAudioFlushed = false;
        bHasPending = false;
        PendingTime = -1.0;
        LastTime = 0.0;
    }

    static AVCodecContext* OpenCodec(AVStream* Stream)
    {
        const AVCodec* Codec = avcodec_find_decoder(Stream->codecpar->codec_id);
        if (!Codec)
            return nullptr;
        AVCodecContext* Context = avcodec_alloc_context3(Codec);
        if (!Context)
            return nullptr;
        if (avcodec_parameters_to_context(Context, Stream->codecpar) < 0 || avcodec_open2(Context, Codec, nullptr) < 0)
        {
            avcodec_free_context(&Context);
            return nullptr;
        }
        return Context;
    }

    static void AllocatePicture(FPicture& Picture, int Width, int Height)
    {
        const int ChromaWidth = (Width + 1) / 2, ChromaHeight = (Height + 1) / 2;
        Picture.Stride[0] = Width;
        Picture.Stride[1] = Picture.Stride[2] = ChromaWidth;
        Picture.Plane[0].assign(static_cast<size_t>(Width) * Height, 16);
        Picture.Plane[1].assign(static_cast<size_t>(ChromaWidth) * ChromaHeight, 128);
        Picture.Plane[2].assign(static_cast<size_t>(ChromaWidth) * ChromaHeight, 128);
    }

    bool Open(const char* Path)
    {
        if (avformat_open_input(&Format, Path, nullptr, nullptr) < 0)
        {
            Format = nullptr;
            return false;
        }
        if (avformat_find_stream_info(Format, nullptr) < 0)
        {
            Release();
            return false;
        }
        VideoStream = av_find_best_stream(Format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        AudioStream = av_find_best_stream(Format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (VideoStream < 0)
        {
            Release();
            return false;
        }
        AVStream* VStream = Format->streams[VideoStream];
        Video = OpenCodec(VStream);
        if (!Video || Video->width <= 0 || Video->height <= 0)
        {
            Release();
            return false;
        }
        Width = Video->width;
        Height = Video->height;
        const AVRational Rate = VStream->avg_frame_rate.num > 0 ? VStream->avg_frame_rate : VStream->r_frame_rate;
        if (Rate.num > 0 && Rate.den > 0)
            FrameDuration = static_cast<double>(Rate.den) / Rate.num;
        VideoStart = VStream->start_time != AV_NOPTS_VALUE ? VStream->start_time * av_q2d(VStream->time_base) : 0.0;
        VideoFrame = av_frame_alloc();
        AudioFrame = av_frame_alloc();
        AllocatePicture(Current, Width, Height);
        AllocatePicture(Pending, Width, Height);

        if (AudioStream >= 0)
        {
            Audio = OpenCodec(Format->streams[AudioStream]);
            if (Audio)
            {
                AVChannelLayout In;
                av_channel_layout_copy(&In, &Audio->ch_layout);
                if (In.order == AV_CHANNEL_ORDER_UNSPEC)
                    av_channel_layout_default(&In, std::max(In.nb_channels, 1));
                AVChannelLayout Out;
                av_channel_layout_default(&Out, 2);
                if (swr_alloc_set_opts2(&Resampler, &Out, AV_SAMPLE_FMT_FLT, MovieRate, &In, Audio->sample_fmt, Audio->sample_rate, 0, nullptr) < 0
                    || swr_init(Resampler) < 0)
                {
                    swr_free(&Resampler);
                    avcodec_free_context(&Audio);
                }
                av_channel_layout_uninit(&In);
                av_channel_layout_uninit(&Out);
            }
            if (!Audio)
                AudioStream = -1;
        }
        bHasPending = DecodeVideo();
        return true;
    }

    // the next packet of a stream, reading on through the file and keeping the other stream's packets for later
    AVPacket* NextPacket(int Want)
    {
        std::deque<AVPacket*>& Queue = Want == VideoStream ? VideoQueue : AudioQueue;
        if (!Queue.empty())
        {
            AVPacket* Packet = Queue.front();
            Queue.pop_front();
            return Packet;
        }
        while (!bDemuxEnded)
        {
            AVPacket* Packet = av_packet_alloc();
            if (!Packet || av_read_frame(Format, Packet) < 0)
            {
                av_packet_free(&Packet);
                bDemuxEnded = true;
                break;
            }
            if (Packet->stream_index == Want)
                return Packet;
            if (Packet->stream_index == VideoStream)
                VideoQueue.push_back(Packet);
            else if (Packet->stream_index == AudioStream)
            {
                if (AudioQueue.size() >= MaxQueuedPackets)
                {
                    av_packet_free(&AudioQueue.front());
                    AudioQueue.pop_front();
                }
                AudioQueue.push_back(Packet);
            }
            else
                av_packet_free(&Packet);
        }
        return nullptr;
    }

    // decodes the next picture into Pending, in yuv 4:2:0 whatever the codec gives. false at the end.
    bool DecodeVideo()
    {
        for (;;)
        {
            const int Result = avcodec_receive_frame(Video, VideoFrame);
            if (Result == 0)
            {
                Scaler = sws_getCachedContext(Scaler, VideoFrame->width, VideoFrame->height, static_cast<AVPixelFormat>(VideoFrame->format),
                    Width, Height, AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
                if (!Scaler)
                    return false;
                uint8_t* Destination[4] = { Pending.Plane[0].data(), Pending.Plane[1].data(), Pending.Plane[2].data(), nullptr };
                const int DestinationStride[4] = { Pending.Stride[0], Pending.Stride[1], Pending.Stride[2], 0 };
                sws_scale(Scaler, VideoFrame->data, VideoFrame->linesize, 0, VideoFrame->height, Destination, DestinationStride);
                int64_t Stamp = VideoFrame->best_effort_timestamp;
                if (Stamp == AV_NOPTS_VALUE)
                    Stamp = VideoFrame->pts;
                double Time;
                if (Stamp == AV_NOPTS_VALUE)
                    Time = LastTime + FrameDuration;
                else
                    Time = Stamp * av_q2d(Format->streams[VideoStream]->time_base) - VideoStart;
                PendingTime = std::max(Time, 0.0);
                LastTime = PendingTime;
                av_frame_unref(VideoFrame);
                return true;
            }
            if (Result != AVERROR(EAGAIN) || bVideoFlushed)
                return false;
            AVPacket* Packet = NextPacket(VideoStream);
            if (Packet)
            {
                avcodec_send_packet(Video, Packet);
                av_packet_free(&Packet);
            }
            else
            {
                avcodec_send_packet(Video, nullptr);
                bVideoFlushed = true;
            }
        }
    }

    bool ReadAudio(std::vector<float>& Out)
    {
        if (!Audio || !Resampler)
            return false;
        for (;;)
        {
            const int Result = avcodec_receive_frame(Audio, AudioFrame);
            if (Result == 0)
            {
                const int Capacity = swr_get_out_samples(Resampler, AudioFrame->nb_samples) + 64;
                const size_t Old = Out.size();
                Out.resize(Old + static_cast<size_t>(Capacity) * 2);
                uint8_t* Destination[1] = { reinterpret_cast<uint8_t*>(Out.data() + Old) };
                const int Got = swr_convert(Resampler, Destination, Capacity, const_cast<const uint8_t**>(AudioFrame->extended_data), AudioFrame->nb_samples);
                av_frame_unref(AudioFrame);
                Out.resize(Old + static_cast<size_t>(std::max(Got, 0)) * 2);
                if (Got > 0)
                    return true;
                continue;
            }
            if (Result != AVERROR(EAGAIN) || bAudioFlushed)
                return false;
            AVPacket* Packet = NextPacket(AudioStream);
            if (Packet)
            {
                avcodec_send_packet(Audio, Packet);
                av_packet_free(&Packet);
            }
            else
            {
                avcodec_send_packet(Audio, nullptr);
                bAudioFlushed = true;
            }
        }
    }
};

FAvMovie::FAvMovie() : Impl(new FImpl) {}
FAvMovie::~FAvMovie() = default;

bool FAvMovie::Open(const char* Path)
{
    Close();
    OpenedPath = Path;
    return Impl->Open(Path);
}

void FAvMovie::Close()
{
    Impl->Release();
}

// reopening is simpler than seeking, and the files are small
void FAvMovie::Rewind()
{
    if (OpenedPath.empty())
        return;
    Impl->Release();
    Impl->Open(OpenedPath.c_str());
}

int FAvMovie::GetWidth() const { return Impl->Width; }
int FAvMovie::GetHeight() const { return Impl->Height; }

double FAvMovie::GetNextFrameTime()
{
    return Impl->bHasPending ? Impl->PendingTime : -1.0;
}

bool FAvMovie::NextFrame()
{
    if (!Impl->bHasPending)
        return false;
    std::swap(Impl->Current, Impl->Pending);
    Impl->bHasPending = Impl->DecodeVideo();
    return true;
}

bool FAvMovie::ReadAudio(std::vector<float>& Out) { return Impl->ReadAudio(Out); }
bool FAvMovie::HasAudio() const { return Impl->Audio && Impl->Resampler; }
const uint8_t* FAvMovie::GetPlane(int Plane) const { return Impl->Current.Plane[Plane].data(); }
int FAvMovie::GetStride(int Plane) const { return Impl->Current.Stride[Plane]; }

#endif
