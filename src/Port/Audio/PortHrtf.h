// port: a head related transfer function set read from an OpenAL Soft .mhr file, for the headphones option. only the
// MinPHR03 layout is read: a sample rate, one or two ears of 24 bit impulse responses at fixed elevations and azimuths in
// one or more fields (rings of distance), and a delay for each response in quarters of a sample. the first ear is used,
// the other is the same ear heard from the mirrored azimuth. a response and its delay are folded into one kernel at the
// output's sample rate, so a sound is placed by two convolutions.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace porthrtf {

// taps in a kernel: the response's 64 or fewer plus the delay of the far ear, at the output's rate
constexpr int KernelLength = 128;

struct Set
{
    bool bLoaded = false;
    int ElevationCount = 0;
    // for each elevation from straight down to straight up: how many azimuths it has, and the first response's number
    std::vector<int> AzimuthCount;
    std::vector<int> First;
    // responses * KernelLength floats
    std::vector<float> Kernels;

    const float* Kernel(int Response) const { return &Kernels[static_cast<size_t>(Response) * KernelLength]; }

    // a cubic through four neighbouring samples, zero outside the response
    static float Sample(const std::vector<float>& Data, float Position)
    {
        const int Base = static_cast<int>(std::floor(Position));
        const float T = Position - static_cast<float>(Base);
        const auto At = [&](int I) { return I >= 0 && I < static_cast<int>(Data.size()) ? Data[I] : 0.f; };
        const float P0 = At(Base - 1), P1 = At(Base), P2 = At(Base + 1), P3 = At(Base + 2);
        return P1 + 0.5f * T * (P2 - P0 + T * (2.f * P0 - 5.f * P1 + 4.f * P2 - P3 + T * (3.f * (P1 - P2) + P3 - P0)));
    }

    // false when the file is missing or not a MinPHR03 set. OutRate is the rate the kernels are made for.
    bool Load(const std::string& Path, int OutRate)
    {
        bLoaded = false;
        FILE* File = fopen(Path.c_str(), "rb");
        if (!File)
            return false;
        std::vector<uint8_t> Data;
        uint8_t Chunk[16384];
        size_t Got;
        while ((Got = fread(Chunk, 1, sizeof(Chunk), File)) > 0)
            Data.insert(Data.end(), Chunk, Chunk + Got);
        fclose(File);

        size_t P = 0;
        const auto Have = [&](size_t Bytes) { return P + Bytes <= Data.size(); };
        if (!Have(8) || memcmp(Data.data(), "MinPHR03", 8) != 0)
            return false;
        P = 8;
        if (!Have(7))
            return false;
        const uint32_t FileRate = Data[P] | (Data[P + 1] << 8) | (Data[P + 2] << 16) | (static_cast<uint32_t>(Data[P + 3]) << 24);
        const int Channels = Data[P + 4] == 0 ? 1 : 2;
        const int ResponseSize = Data[P + 5];
        const int FieldCount = Data[P + 6];
        P += 7;
        if (FileRate < 8000 || ResponseSize < 8 || ResponseSize > 128 || FieldCount < 1 || OutRate < 8000)
            return false;

        // the field nearest the head is the one used: its elevations and azimuths
        struct FField { int Distance; std::vector<int> Azimuths; };
        std::vector<FField> Fields;
        int Total = 0;
        for (int F = 0; F < FieldCount; F++)
        {
            if (!Have(3))
                return false;
            FField Field;
            Field.Distance = Data[P] | (Data[P + 1] << 8);
            const int Elevations = Data[P + 2];
            P += 3;
            if (Elevations < 1 || !Have(static_cast<size_t>(Elevations)))
                return false;
            for (int E = 0; E < Elevations; E++)
            {
                Field.Azimuths.push_back(Data[P + E]);
                Total += Data[P + E];
            }
            P += Elevations;
            Fields.push_back(Field);
        }
        const size_t CoefficientBytes = static_cast<size_t>(Total) * ResponseSize * Channels * 3;
        if (!Have(CoefficientBytes + static_cast<size_t>(Total) * Channels))
            return false;
        const size_t CoefficientsAt = P;
        const size_t DelaysAt = P + CoefficientBytes;

        // the first field's responses come first in the file
        int Used = 0;
        for (int Count : Fields[0].Azimuths)
            Used += Count;
        ElevationCount = static_cast<int>(Fields[0].Azimuths.size());
        AzimuthCount = Fields[0].Azimuths;
        First.assign(ElevationCount, 0);
        for (int E = 1; E < ElevationCount; E++)
            First[E] = First[E - 1] + AzimuthCount[E - 1];

        const float Ratio = static_cast<float>(FileRate) / static_cast<float>(OutRate);
        Kernels.assign(static_cast<size_t>(Used) * KernelLength, 0.f);
        std::vector<float> Response(ResponseSize);
        double Energy = 0.0;
        for (int I = 0; I < Used; I++)
        {
            for (int S = 0; S < ResponseSize; S++)
            {
                const size_t At = CoefficientsAt + (static_cast<size_t>(I) * ResponseSize + S) * Channels * 3;
                int32_t V = Data[At] | (Data[At + 1] << 8) | (Data[At + 2] << 16);
                if (V & 0x800000)
                    V -= 0x1000000;
                Response[S] = static_cast<float>(V) * (1.f / 8388608.f);
            }
            // a delay is in quarters of a sample at the file's rate
            const float Delay = static_cast<float>(Data[DelaysAt + static_cast<size_t>(I) * Channels]) * 0.25f;
            float* Out = &Kernels[static_cast<size_t>(I) * KernelLength];
            for (int M = 0; M < KernelLength; M++)
            {
                Out[M] = Sample(Response, static_cast<float>(M) * Ratio - Delay);
                Energy += static_cast<double>(Out[M]) * Out[M];
            }
        }
        // the average ear should carry about what a panned voice has: a source in front or to the side is near 1
        const double Mean = Energy / std::max(Used, 1);
        const float Scale = Mean > 1e-9 ? static_cast<float>(std::sqrt(0.6 / Mean)) : 1.f;
        for (float& K : Kernels)
            K *= Scale;
        bLoaded = true;
        return true;
    }

    // the responses for a source Azimuth degrees from straight ahead (positive to the right) and Elevation degrees above
    // the horizon: one per ear. the stored ear is the left, azimuths counting round clockwise.
    void Pick(float Azimuth, float Elevation, int& Left, int& Right) const
    {
        const float EV = std::clamp((Elevation + 90.f) / 180.f, 0.f, 1.f) * static_cast<float>(ElevationCount - 1);
        const int E = std::clamp(static_cast<int>(std::lround(EV)), 0, ElevationCount - 1);
        const int Count = AzimuthCount[E];
        const auto Index = [&](float Degrees)
        {
            float Turn = std::fmod(Degrees / 360.f, 1.f);
            if (Turn < 0.f)
                Turn += 1.f;
            return static_cast<int>(std::lround(Turn * static_cast<float>(Count))) % Count;
        };
        Left = First[E] + Index(Azimuth);
        Right = First[E] + Index(-Azimuth);
    }
};

}
