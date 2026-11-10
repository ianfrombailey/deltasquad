// a reverb driven by I3DL2 listener values, standing in for the xbox's DSP effect. the sound is the port's own.
#pragma once
#include <vector>

struct FI3DL2Params
{
    int Room = -10000, RoomHF = -10000;  // millibels
    float RoomRolloffFactor = 0.f;
    float DecayTime = 1.f, DecayHFRatio = 0.5f;
    int Reflections = -10000;
    float ReflectionsDelay = 0.f;
    int Reverb = -10000;
    float ReverbDelay = 0.f;
    float Diffusion = 100.f, Density = 100.f;  // percent
    float HFReference = 5000.f;
};

class FI3DL2Reverb
{
public:
    explicit FI3DL2Reverb(int InRate);
    void SetParams(const FI3DL2Params& InParams);
    // reads the stereo send and adds the wet signal to Out
    void Process(const float* Send, float* Out, int Frames);
    bool IsActive() const { return bActive; }

private:
    struct FDelay
    {
        std::vector<float> Buffer;
        int Pos = 0;
        void Resize(int Length) { Buffer.assign(Length > 0 ? Length : 1, 0.f); Pos = 0; }
        float Read(int Back) const
        {
            const int N = static_cast<int>(Buffer.size());
            int I = Pos - Back;
            while (I < 0)
                I += N;
            return Buffer[I % N];
        }
        void Write(float V)
        {
            Buffer[Pos] = V;
            Pos = (Pos + 1) % static_cast<int>(Buffer.size());
        }
    };

    static constexpr int Lines = 8;
    static constexpr int Diffusers = 4;
    int Rate;
    bool bActive = false;
    FI3DL2Params Params;
    float InputLowpass = 0.f, InputState = 0.f;
    float ReflectionsGain = 0.f, ReverbGain = 0.f;
    int ReflectionsDelay = 0, LateDelay = 0;
    FDelay PreDelay;
    FDelay Diffuser[Diffusers];
    float DiffuserCoefficient = 0.f;
    FDelay Line[Lines];
    float LineFeedback[Lines] = {};
    float LineDamping[Lines] = {};
    float LineState[Lines] = {};
};
