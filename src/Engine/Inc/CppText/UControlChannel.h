    // the output device at 0x64. text written to it goes out as a reliable bunch.
    class FControlOutput : public FOutputDevice
    {
    public:
        UControlChannel* Channel;
        // 0x00059327
        void Serialize(const TCHAR* Text, EName Event) override;
    };
    FControlOutput Output;

    // 0x00053a23
    void StaticConstructor();
    // 0x000529ee
    UControlChannel() { Output.Channel = this; }
    // 0x00053ae3
    void ReceivedBunch(class FInBunch& Bunch) override;

    // 0x00058c4b
    FString Describe() override;
    // 0x00054ece
    void Destroy() override;
