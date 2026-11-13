// the audio device. plays the xact banks the xbox build plays, through the port's sound output.
#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnAudio.h"
#include "PortAudio.h"
#include "XboxAdpcm.h"
#include "I3DL2Reverb.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#ifndef __vita__
#include <sys/mman.h>
#endif
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

static const int OutputRate = 44100;
static const int SamplesPerBlock = xboxadpcm::SamplesPerBlock;

static uint32_t ReadU32(const uint8_t* Data) { uint32_t V; memcpy(&V, Data, 4); return V; }
static uint16_t ReadU16(const uint8_t* Data) { uint16_t V; memcpy(&V, Data, 2); return V; }

struct FXactWave
{
    const uint8_t* Data = nullptr;
    uint32_t Blocks = 0;
    int Channels = 1;
    int Rate = 44100;
};

struct FXactCue
{
    int Wave;
    bool bLoop;
};

// a read-only mapping of a whole file
struct FMappedFile
{
    const uint8_t* Data = nullptr;
    size_t Size = 0;

    ~FMappedFile()
    {
#ifdef __vita__
        delete[] Data;
#else
        if (Data)
            munmap(const_cast<uint8_t*>(Data), Size);
#endif
    }

    bool Open(const std::string& Path)
    {
        const int File = open(Path.c_str(), O_RDONLY);
        if (File < 0)
            return false;
        struct stat Info;
        if (fstat(File, &Info) == 0 && Info.st_size > 0)
        {
#ifdef __vita__
            // the vita has no mmap. the file is read whole until the vita's sound streams its banks.
            uint8_t* Bytes = new (std::nothrow) uint8_t[Info.st_size];
            if (Bytes && read(File, Bytes, Info.st_size) == Info.st_size)
            {
                Data = Bytes;
                Size = Info.st_size;
            }
            else
                delete[] Bytes;
#else
            void* Mapped = mmap(nullptr, Info.st_size, PROT_READ, MAP_PRIVATE, File, 0);
            if (Mapped != MAP_FAILED)
            {
                Data = static_cast<const uint8_t*>(Mapped);
                Size = Info.st_size;
            }
#endif
        }
        close(File);
        return Data != nullptr;
    }
};

// a wave bank and the sound bank that names its cues
struct FXactBank
{
    FMappedFile Waves;
    FMappedFile Sounds;
    std::vector<FXactWave> Entries;
    std::unordered_map<std::string, FXactCue> Cues;

    bool LoadWaves()
    {
        const uint8_t* D = Waves.Data;
        if (Waves.Size < 0x28 || memcmp(D, "WBND", 4) != 0)
            return false;
        // segments are offset, length pairs: bank data, entries, seek tables, wave data
        const uint32_t Bank = ReadU32(D + 0x08);
        const uint32_t Meta = ReadU32(D + 0x10);
        const uint32_t Base = ReadU32(D + 0x20);
        const uint32_t Count = ReadU32(D + Bank + 4);
        const uint32_t MetaSize = ReadU32(D + Bank + 0x18);
        for (uint32_t i = 0; i < Count; i++)
        {
            const uint8_t* E = D + Meta + i * MetaSize;
            const uint32_t Format = ReadU32(E + 4);
            FXactWave Wave;
            Wave.Channels = (Format >> 2) & 7;
            Wave.Rate = (Format >> 5) & 0x3ffff;
            Wave.Data = D + Base + ReadU32(E + 8);
            Wave.Blocks = Wave.Channels ? ReadU32(E + 12) / (36 * Wave.Channels) : 0;
            Entries.push_back(Wave);
        }
        return true;
    }

    // cue, then sound, then either the wave itself or a track with one play event
    bool LoadCues()
    {
        const uint8_t* D = Sounds.Data;
        if (Sounds.Size < 0x38 || memcmp(D, "SDBK", 4) != 0)
            return false;
        const uint32_t CueCount = ReadU32(D + 0x1c) & 0xffff;
        const uint8_t* CueTable = D + 0x38;
        const uint8_t* SoundTable = CueTable + CueCount * 20;
        for (uint32_t i = 0; i < CueCount; i++)
        {
            const uint8_t* Cue = CueTable + i * 20;
            const uint8_t* Sound = SoundTable + ReadU16(Cue + 2) * 20;
            const uint32_t First = ReadU32(Sound);
            FXactCue Result = { -1, false };
            if (Sound[11] & 8)
                Result.Wave = static_cast<int>(First);
            else
            {
                const uint32_t Track = ReadU32(D + First);
                const uint8_t* Event = D + (Track >> 8);
                Result.Wave = ReadU16(Event + 8);
                Result.bLoop = ReadU16(Event + 6) == 0xffff;
            }
            if (Result.Wave >= 0 && Result.Wave < static_cast<int>(Entries.size()))
                Cues[reinterpret_cast<const char*>(D + ReadU32(Cue + 4))] = Result;
        }
        return true;
    }
};

static void DecodeBlock(const FXactWave& Wave, uint32_t Block, int16_t* Out)
{
    xboxadpcm::DecodeBlock(Wave.Data + Block * 36 * Wave.Channels, Wave.Channels, Out);
}

// what the audio thread plays. the wave and position change only with the mixer lock held.
struct FMixVoice
{
    const FXactWave* Wave = nullptr;
    bool bLoop = false;
    uint32_t Block = 0;
    double Position = 0.0;
    int16_t Samples[2 * SamplesPerBlock];
    float CurrentLeft = 0.f;
    float CurrentRight = 0.f;
    std::atomic<bool> bFinished{ false };
    std::atomic<bool> bPaused{ false };
    std::atomic<float> Left{ 0.f };
    std::atomic<float> Right{ 0.f };
    std::atomic<float> Step{ 1.f };
    // what positional voices feed the reverb, 0 for the rest
    std::atomic<float> Send{ 0.f };
    float CurrentSend = 0.f;

    // the first sample of the block after this one, for interpolating across the seam
    int NextBlockSample(int Channel) const
    {
        uint32_t Next = Block + 1;
        if (Next >= Wave->Blocks)
        {
            if (!bLoop)
                return Samples[Channel * SamplesPerBlock + SamplesPerBlock - 1];
            Next = 0;
        }
        return static_cast<int16_t>(ReadU16(Wave->Data + Next * 36 * Wave->Channels + Channel * 4));
    }

    void Mix(float* Out, float* SendOut, int Frames)
    {
        const float TargetSend = Send.load(std::memory_order_relaxed);
        const float RampSend = (TargetSend - CurrentSend) / Frames;
        if (TargetSend == 0.f && CurrentSend == 0.f)
            SendOut = nullptr;
        const float TargetLeft = Left.load(std::memory_order_relaxed);
        const float TargetRight = Right.load(std::memory_order_relaxed);
        const float RampLeft = (TargetLeft - CurrentLeft) / Frames;
        const float RampRight = (TargetRight - CurrentRight) / Frames;
        const double Rate = Step.load(std::memory_order_relaxed);
        for (int i = 0; i < Frames; i++)
        {
            CurrentLeft += RampLeft;
            CurrentRight += RampRight;
            const int Index = static_cast<int>(Position);
            const float Fraction = static_cast<float>(Position - Index);
            float Channel[2];
            for (int C = 0; C < Wave->Channels && C < 2; C++)
            {
                const int A = Samples[C * SamplesPerBlock + Index];
                const int B = Index + 1 < SamplesPerBlock ? Samples[C * SamplesPerBlock + Index + 1] : NextBlockSample(C);
                Channel[C] = (A + (B - A) * Fraction) / 32768.f;
            }
            if (Wave->Channels == 1)
                Channel[1] = Channel[0];
            Out[i * 2] += Channel[0] * CurrentLeft;
            Out[i * 2 + 1] += Channel[1] * CurrentRight;
            CurrentSend += RampSend;
            if (SendOut)
            {
                SendOut[i * 2] += Channel[0] * CurrentSend;
                SendOut[i * 2 + 1] += Channel[1] * CurrentSend;
            }

            Position += Rate;
            while (Position >= SamplesPerBlock)
            {
                Position -= SamplesPerBlock;
                if (++Block >= Wave->Blocks)
                {
                    if (!bLoop)
                    {
                        Wave = nullptr;
                        bFinished.store(true);
                        return;
                    }
                    Block = 0;
                }
                DecodeBlock(*Wave, Block, Samples);
            }
        }
    }
};

class UPortAudioSubsystem;

class FPortSource : public FAbstractSource
{
public:
    FMixVoice Voice;

    FPortSource(UAudioSubsystem* InAudio) : FAbstractSource(InAudio) {}

    void Clear() override;
    UBOOL Play() override;
    UBOOL Pause(UBOOL bPause) override
    {
        bPaused = bPause;
        Voice.bPaused.store(bPause != 0);
        return 1;
    }
    UBOOL IsPlaying() override { return bInUse && Sound && !IsFinished(); }
    UBOOL IsFinished() override { return Voice.bFinished.load(); }
    UBOOL IsPaused() override { return bPaused; }
    UBOOL IsQueued() override { return 0; }
    UBOOL Update(FLOAT DeltaTime) override
    {
        UpdateGains();
        return 1;
    }

    void UpdateGains();
};

class UPortAudioSubsystem : public UAudioSubsystem
{
    DECLARE_CLASS(UPortAudioSubsystem, UAudioSubsystem, 0x4, UObject)
public:
    FListener PortListeners[4];
    std::vector<FPortSource*> Voices;
    FPortSource* Transient = nullptr;
    std::vector<std::unique_ptr<FXactBank>> Banks;
    std::unordered_map<std::string, int> BankByPackage;
    std::mutex MixerLock;
    bool bOutputStarted = false;
    // the zone's reverb and what positional voices send it. changed only with the mixer lock held.
    FI3DL2Reverb Reverb{ OutputRate };
    FLOAT RoomRolloff = 0.f;
    std::vector<float> SendBuffer;
    // a playing movie's sound, stereo floats. changed only with the mixer lock held.
    std::vector<float> MovieSamples;
    size_t MovieRead = 0;
    // voices to mix, a config property as on the xbox (0x2a0 there); no initializer, so the config value is kept
    INT Channels;

    // as xbox 0x002453c8: the settings are config properties, so the sound menu's set ini: and get ini: reach them.
    // ReverseStereo, UsePrecache, DopplerFactor and RollOff are left out because the port mixer has none of them.
    void StaticConstructor()
    {
        UClass* Class = GetClass();
        const auto Float = [&](const TCHAR* Name, FLOAT& Member)
        {
            new(Class, Name, RF_Public) UFloatProperty(static_cast<INT>(reinterpret_cast<BYTE*>(&Member) - reinterpret_cast<BYTE*>(static_cast<UObject*>(this))), TEXT("XBoxAudio"), CPF_Config);
        };
        Float(TEXT("MusicVolume"), MusicVolume);
        Float(TEXT("SoundVolume"), SoundVolume);
        Float(TEXT("VoiceVolume"), VoiceVolume);
        new(Class, TEXT("Channels"), RF_Public) UIntProperty(static_cast<INT>(reinterpret_cast<BYTE*>(&Channels) - reinterpret_cast<BYTE*>(static_cast<UObject*>(this))), TEXT("XBoxAudio"), CPF_Config);
        Float(TEXT("DuckMusicMultiplier"), DuckLevels[0]);
        Float(TEXT("DuckVoiceMultiplier"), DuckLevels[1]);
        Float(TEXT("DuckSFXMultiplier"), DuckLevels[2]);
        Float(TEXT("DuckFadeIn"), DuckAttackTime);
        Float(TEXT("DuckFadeOut"), DuckReleaseTime);
        Float(TEXT("ForceClampSFXRadius"), MaxRadius[0]);
        Float(TEXT("ForceClampAmbientRadius"), MaxRadius[1]);
        Float(TEXT("ForceClampVoiceRadius"), MaxRadius[2]);
    }

    UBOOL Init() override
    {
        for (INT i = 0; i < ARRAY_COUNT(PortListeners); i++)
            PortListeners[i].Init(this, i);

        // port: a missing Channels key would leave no voices
        if (Channels <= 0)
            Channels = 32;
        for (INT i = 0; i < Channels; i++)
            Voices.push_back(new FPortSource(this));
        Transient = new FPortSource(this);

        GAudioSubsystem = this;
        bOutputStarted = port::StartAudio(OutputRate, &UPortAudioSubsystem::Render, this);
        if (!bOutputStarted)
            GLog->Logf(TEXT("PortAudio: no sound output"));
        return UAudioSubsystem::Init();
    }

    void Destroy() override
    {
        if (bOutputStarted)
            port::StopAudio();
        bOutputStarted = false;
        for (FPortSource* Voice : Voices)
            delete Voice;
        Voices.clear();
        delete Transient;
        Transient = nullptr;
        if (GAudioSubsystem == this)
            GAudioSubsystem = nullptr;
        UAudioSubsystem::Destroy();
    }

    static void Render(float* Out, int Frames, void* User)
    {
        memset(Out, 0, Frames * 2 * sizeof(float));
        UPortAudioSubsystem* Self = static_cast<UPortAudioSubsystem*>(User);
        // the game thread holds this only to start or stop a voice, so missing it costs one quiet buffer at most
        if (!Self->MixerLock.try_lock())
            return;
        Self->SendBuffer.assign(Frames * 2, 0.f);
        for (FPortSource* Source : Self->Voices)
            Self->MixVoice(Source, Out, Frames);
        Self->MixVoice(Self->Transient, Out, Frames);
        Self->Reverb.Process(Self->SendBuffer.data(), Out, Frames);
        Self->MixMovie(Out, Frames);
        Self->MixerLock.unlock();
        for (int i = 0; i < Frames * 2; i++)
            Out[i] = std::clamp(Out[i], -1.f, 1.f);
    }

    void MixMovie(float* Out, int Frames)
    {
        const size_t Count = std::min<size_t>(Frames * 2, MovieSamples.size() - MovieRead);
        for (size_t i = 0; i < Count; i++)
            Out[i] += MovieSamples[MovieRead + i];
        MovieRead += Count;
    }

    void MixVoice(FPortSource* Source, float* Out, int Frames)
    {
        if (Source->Voice.Wave && !Source->Voice.bPaused.load())
            Source->Voice.Mix(Out, SendBuffer.data(), Frames);
    }

    // the bank for a package, opened the first time. file names are upper case on the disc.
    FXactBank* FindBank(const std::string& Package, INT* OutIndex)
    {
        auto Found = BankByPackage.find(Package);
        if (Found != BankByPackage.end())
        {
            *OutIndex = Found->second;
            return Found->second >= 0 ? Banks[Found->second].get() : nullptr;
        }
        const std::string Directory = std::string(appBaseDir()) + "../Sounds/";
        auto Bank = std::make_unique<FXactBank>();
        bool bLoaded = Bank->Waves.Open(Directory + Package + ".xwb") && Bank->Sounds.Open(Directory + Package + ".xsb")
            && Bank->LoadWaves() && Bank->LoadCues();
        if (!bLoaded)
        {
            GLog->Logf(TEXT("PortAudio: no bank for %s"), Package.c_str());
            BankByPackage[Package] = -1;
            *OutIndex = -1;
            return nullptr;
        }
        GLog->Logf(TEXT("PortAudio: bank %s, %i waves, %i cues"), Package.c_str(), (INT)Bank->Entries.size(), (INT)Bank->Cues.size());
        Banks.push_back(std::move(Bank));
        *OutIndex = static_cast<INT>(Banks.size()) - 1;
        BankByPackage[Package] = *OutIndex;
        return Banks.back().get();
    }

    static std::string Upper(const TCHAR* Text)
    {
        std::string Result(Text);
        for (char& C : Result)
            C = static_cast<char>(toupper(static_cast<unsigned char>(C)));
        return Result;
    }

    // as the xbox: the outermost package names the bank, the upper case path names the cue
    void RegisterSound(USound* Sound) override
    {
        INT BankIndex = -1;
        FXactBank* Bank = FindBank(Upper(Sound->GetOutermostPackage()->GetName()), &BankIndex);
        if (!Bank)
            return;
        auto Cue = Bank->Cues.find(Upper(Sound->GetPathName()));
        if (Cue == Bank->Cues.end())
        {
            GLog->Logf(TEXT("PortAudio: no cue for %s"), Sound->GetPathName());
            return;
        }
        const FXactWave& Wave = Bank->Entries[Cue->second.Wave];
        Sound->SetXBBankHandle(BankIndex);
        Sound->SetHandle(Cue->second.Wave + 1);
        if (Cue->second.bLoop)
            Sound->Looping = 1;
        Sound->SetDuration(Wave.Rate ? static_cast<FLOAT>(Wave.Blocks) * SamplesPerBlock / Wave.Rate : 0.f);
    }

    void UnregisterSound(USound* Sound) override { Sound->SetHandle(0); }

    FLOAT GetSoundDuration(USound* Sound) override
    {
        if (!Sound->GetHandle())
            RegisterSound(Sound);
        if (!Sound->GetHandle())
            return 0.f;
        const FXactWave& Wave = Banks[Sound->GetXBBankHandle()]->Entries[Sound->GetHandle() - 1];
        return Wave.Rate ? static_cast<FLOAT>(Wave.Blocks) * SamplesPerBlock / Wave.Rate : 0.f;
    }

    const FXactWave* WaveFor(USound* Sound)
    {
        return Sound->GetHandle() ? &Banks[Sound->GetXBBankHandle()]->Entries[Sound->GetHandle() - 1] : nullptr;
    }

    INT GetSourceCount() override { return static_cast<INT>(Voices.size()); }
    FAbstractSource* GetSourceByIndex(INT Index) override { return Voices[Index]; }
    FAbstractSource* GetTransientSource() override { return Transient; }

    // the found voice becomes the spare and the spare takes its slot
    void SetTransientSource(FAbstractSource* Source) override
    {
        for (FPortSource*& Voice : Voices)
        {
            if (Voice == Source)
            {
                Voice = Transient;
                Transient = static_cast<FPortSource*>(Source);
                return;
            }
        }
    }

    // follows 0x24640a. the queued source is copied to the spare voice, which then takes a slot.
    void PlaySource(FAbstractSource* Source) override
    {
        if (Viewport && Source->Sound && Source->Sound->IsValid())
        {
            if (!Source->Sound->GetHandle())
            {
                GLog->Logf(TEXT("WARNING : UPortAudioSubsystem::PlaySource() :  Attempting to play unregistered sound! Ignoring Play!"));
                return;
            }
            const UBOOL bStartPaused = Source->IsQueued() ? Source->bPaused : 0;
            Source->Volume = std::clamp(Source->Volume, 0.f, 1.f);
            Source->Pitch = std::clamp(Source->Pitch, 0.5f, 2.f);
            FPortSource* Spare = Transient;
            *static_cast<FAbstractSource*>(Spare) = *Source;
            if (FindSource())
            {
                Spare->Play();
                Spare->StartTime = 0.0;
                if (bStartPaused)
                    Spare->Pause(1);
                return;
            }
        }
        Source->Clear();
    }

    // a voice that reached its end is freed here: the update loop still reads the sound after Update
    void PlatformUpdate(FSceneNode* SceneNode, FLOAT DeltaTime) override
    {
        for (FPortSource* Source : Voices)
            if (Source->bInUse && Source->IsFinished())
                Source->Clear();
    }

    void PlatformTick(FLOAT DeltaTime) override {}
    void UpdateListener(FListener* Listener) override {}
    void SetVoiceNetRate(INT Rate) override {}
    INT GetVoiceNetRate() override { return 0; }
    void SetEnvironmentEffect(UI3DL2Listener* Effect, UI3DL2Listener* EffectXBox) override;
    FListener* GetListener(INT ViewportIndex) override { return &PortListeners[ViewportIndex]; }
};

IMPLEMENT_CLASS(UPortAudioSubsystem, PortDrv)

static_assert(!std::is_abstract_v<UPortAudioSubsystem>);

void FPortSource::Clear()
{
    UPortAudioSubsystem* Subsystem = static_cast<UPortAudioSubsystem*>(Audio);
    {
        std::lock_guard<std::mutex> Guard(Subsystem->MixerLock);
        Voice.Wave = nullptr;
    }
    Voice.bFinished.store(false);
    Voice.bPaused.store(false);
    FAbstractSource::Clear();
}

UBOOL FPortSource::Play()
{
    UPortAudioSubsystem* Subsystem = static_cast<UPortAudioSubsystem*>(Audio);
    const FXactWave* Wave = Sound ? Subsystem->WaveFor(Sound) : nullptr;
    if (!Wave || !Wave->Blocks)
    {
        Clear();
        return 0;
    }
    UpdateGains();
    std::lock_guard<std::mutex> Guard(Subsystem->MixerLock);
    Voice.bLoop = (Flags & 2) != 0;
    Voice.Block = 0;
    Voice.Position = 0.0;
    Voice.CurrentLeft = 0.f;
    Voice.CurrentRight = 0.f;
    Voice.bFinished.store(false);
    DecodeBlock(*Wave, 0, Voice.Samples);
    Voice.Wave = Wave;
    return 1;
}

// as the xbox's 0x002469d0: the xbox effect when given, clamped into an i3dl2 listener with the room level at full
void UPortAudioSubsystem::SetEnvironmentEffect(UI3DL2Listener* Effect, UI3DL2Listener* EffectXBox)
{
    UI3DL2Listener* Listener = EffectXBox ? EffectXBox : Effect;
    if (Listener == CurrentEffect)
        return;
    FI3DL2Params P;
    if (!Listener)
    {
        P.Room = P.RoomHF = P.Reflections = P.Reverb = -10000;
        P.DecayTime = 0.1f;
        P.DecayHFRatio = 0.5f;
        P.HFReference = 5000.f;
    }
    else
    {
        P.Room = 0;
        P.RoomHF = Clamp(Listener->RoomHF, -10000, 0);
        P.RoomRolloffFactor = Clamp(Listener->RoomRolloffFactor, 0.f, 9.999f);
        P.DecayTime = Clamp(Listener->DecayTime, 0.1f, 20.f);
        P.DecayHFRatio = Clamp(Listener->DecayHFRatio, 0.1f, 2.f);
        P.Reflections = Clamp(Listener->Reflections, -10000, 1000);
        P.ReflectionsDelay = Clamp(Listener->ReflectionsDelay, 0.f, 0.2999f);
        P.Reverb = Clamp(Listener->Reverb, -10000, 2000);
        P.ReverbDelay = Clamp(Listener->ReverbDelay, 0.f, 0.1f);
        P.Diffusion = Clamp(Listener->EnvironmentDiffusion, 0.f, 100.f);
        P.Density = Clamp(Listener->Density, 0.f, 100.f);
        P.HFReference = Clamp(Listener->HFReference, 20.f, 20000.f);
    }
    {
        std::lock_guard<std::mutex> Lock(MixerLock);
        Reverb.SetParams(P);
    }
    RoomRolloff = P.RoomRolloffFactor;
    CurrentEffect = Listener;
    GLog->Logf(TEXT("PortAudio: reverb %s"), Listener ? Listener->GetPathName() : TEXT("off"));
}

// volume by category, then a distance falloff and a pan for sounds with a place. the falloff and pan are the port's own.
void FPortSource::UpdateGains()
{
    if (!Sound)
        return;
    const FLOAT Master = Audio->GetMasterVolumeMultiplier(Sound->GetParams()->Category);
    FLOAT Left = Volume * Master;
    FLOAT Right = Left;
    FLOAT SendGain = 0.f;
    if (!(Flags & 0x100))
    {
        FListener* Listener = Audio->GetListener(ViewportIndex);
        const FVector Relative = Listener->WorldToCamera.TransformFVector(Location);
        const FLOAT Distance = Relative.Size();
        if (!(Flags & 0x1000))
        {
            const FLOAT Attenuation = Clamp(1.f - Distance / (SmoothedRadius * 100.f), 0.f, 1.f);
            // the reverb falls off with distance by the room rolloff factor, and stops past the radius
            const FLOAT Rolloff = Min(static_cast<UPortAudioSubsystem*>(Audio)->RoomRolloff, 1.f);
            SendGain = Attenuation > 0.f ? Left * (1.f + (Attenuation - 1.f) * Rolloff) : 0.f;
            Left *= Attenuation;
            Right *= Attenuation;
        }
        else
            SendGain = Left;
        if (Distance > 1.f)
        {
            const FLOAT Pan = Clamp(Relative.X / Distance, -1.f, 1.f);
            Left *= Min(1.f, 1.f - Pan);
            Right *= Min(1.f, 1.f + Pan);
        }
    }
    const FXactWave* Wave = static_cast<UPortAudioSubsystem*>(Audio)->WaveFor(Sound);
    Voice.Left.store(Left, std::memory_order_relaxed);
    Voice.Right.store(Right, std::memory_order_relaxed);
    Voice.Send.store(SendGain, std::memory_order_relaxed);
    if (Wave)
        Voice.Step.store(Pitch * Wave->Rate / OutputRate, std::memory_order_relaxed);
}

// the sound of a movie goes straight to the output, past the voices
void PortMovieAudioQueue(const float* Stereo, int Frames)
{
    UPortAudioSubsystem* Subsystem = Cast<UPortAudioSubsystem>(GAudioSubsystem);
    if (!Subsystem)
        return;
    std::lock_guard<std::mutex> Guard(Subsystem->MixerLock);
    Subsystem->MovieSamples.erase(Subsystem->MovieSamples.begin(), Subsystem->MovieSamples.begin() + Subsystem->MovieRead);
    Subsystem->MovieRead = 0;
    Subsystem->MovieSamples.insert(Subsystem->MovieSamples.end(), Stereo, Stereo + Frames * 2);
}

int PortMovieAudioQueued()
{
    UPortAudioSubsystem* Subsystem = Cast<UPortAudioSubsystem>(GAudioSubsystem);
    if (!Subsystem)
        return 0;
    std::lock_guard<std::mutex> Guard(Subsystem->MixerLock);
    return static_cast<int>((Subsystem->MovieSamples.size() - Subsystem->MovieRead) / 2);
}

void PortMovieAudioClear()
{
    UPortAudioSubsystem* Subsystem = Cast<UPortAudioSubsystem>(GAudioSubsystem);
    if (!Subsystem)
        return;
    std::lock_guard<std::mutex> Guard(Subsystem->MixerLock);
    Subsystem->MovieSamples.clear();
    Subsystem->MovieRead = 0;
}
