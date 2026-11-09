// plays an xbox .xmv movie: a wmv2 video stream in the xmv container. decoding follows the game's own decoder.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class FXmvMovie
{
public:
    FXmvMovie();
    ~FXmvMovie();

    bool Open(const char* Path);
    void Close();
    // back to the first frame
    void Rewind();

    int GetWidth() const;
    int GetHeight() const;

    // when the next frame is due, in seconds from the start of the movie. negative when there are no more.
    double GetNextFrameTime();

    // decodes the next frame. false at the end of the file.
    bool NextFrame();

    // appends one more packet of sound as stereo floats, all the tracks summed. false at the end of the file.
    bool ReadAudio(std::vector<float>& Out);
    bool HasAudio() const;

    // plane 0 is luma, 1 and 2 are half size chroma
    const uint8_t* GetPlane(int Plane) const;
    int GetStride(int Plane) const;

private:
    struct FImpl;
    std::unique_ptr<FImpl> Impl;
};
