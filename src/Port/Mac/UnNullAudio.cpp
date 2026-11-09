// the audio device that plays nothing. has no voices and one listener per viewport slot.
#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnAudio.h"

class UNullAudioSubsystem : public UAudioSubsystem
{
    DECLARE_CLASS(UNullAudioSubsystem, UAudioSubsystem, 0x4, UObject)
public:
    FListener NullListeners[4];

    UBOOL Init() override
    {
        for (INT i = 0; i < ARRAY_COUNT(NullListeners); i++)
            NullListeners[i].Init(this, i);
        GAudioSubsystem = this;
        return UAudioSubsystem::Init();
    }

    void RegisterSound(USound* Sound) override {}
    void UnregisterSound(USound* Sound) override {}
    INT GetSourceCount() override { return 0; }
    FAbstractSource* GetSourceByIndex(INT Index) override { return nullptr; }
    void SetVoiceNetRate(INT Rate) override {}
    INT GetVoiceNetRate() override { return 0; }
    void SetEnvironmentEffect(UI3DL2Listener* Effect, UI3DL2Listener* EffectXBox) override {}
    FListener* GetListener(INT ViewportIndex) override { return &NullListeners[ViewportIndex]; }
    void UpdateListener(FListener* Listener) override {}
    void PlaySource(FAbstractSource* Source) override {}
    void PlatformUpdate(FSceneNode* SceneNode, FLOAT DeltaTime) override {}
    void PlatformTick(FLOAT DeltaTime) override {}
};

IMPLEMENT_CLASS(UNullAudioSubsystem, MacDrv)

static_assert(!std::is_abstract_v<UNullAudioSubsystem>);
