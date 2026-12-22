// plays the pc game's movies (.avi with msmpeg4 video, .mpg with mpeg-1) through ffmpeg. it has the shape of FXmvMovie,
// so the movie player drives either one: a frame at a time as yuv 4:2:0 planes, and the sound as stereo floats.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class FAvMovie
{
public:
    FAvMovie();
    ~FAvMovie();

    bool Open(const char* Path);
    void Close();
    // back to the first frame
    void Rewind();

    int GetWidth() const;
    int GetHeight() const;

    // when the next frame is due, in seconds from the start of the movie. negative when there are no more.
    double GetNextFrameTime();

    // makes the next frame the current one. false at the end of the file.
    bool NextFrame();

    // appends one more decoded piece of sound as stereo floats at 44100 Hz. false at the end of the file.
    bool ReadAudio(std::vector<float>& Out);
    bool HasAudio() const;

    // plane 0 is luma, 1 and 2 are half size chroma
    const uint8_t* GetPlane(int Plane) const;
    int GetStride(int Plane) const;

private:
    struct FImpl;
    std::unique_ptr<FImpl> Impl;
    std::string OpenedPath;
};
