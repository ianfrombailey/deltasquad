#pragma once

class UStateAbstractAttack;

// the attack states' move mode singletons, stateless. UStateAbstractAttack::CurMoveMode points at one.
class FMoveMode
{
public:
    virtual ~FMoveMode() = default;
    // +0x00. mode ids the state's next decision must avoid.
    virtual INT ExcludedModes() const { return 0; }
    // +0x04. once, on the first update in this mode.
    virtual void Begin(UStateAbstractAttack* State) {}
    // +0x08. empty in every mode; runs before a mode change.
    virtual void Unknown08(UStateAbstractAttack* State) {}
    // +0x0c
    virtual UBOOL CanShoot(UStateAbstractAttack* State) const { return 1; }
    // +0x10
    virtual void Activate(UStateAbstractAttack* State) {}
    // +0x14
    virtual void Deactivate(UStateAbstractAttack* State) {}
    // +0x18. a mode that can be changed and is no longer valid ends.
    virtual UBOOL IsValid(UStateAbstractAttack* State) const { return 1; }
    // +0x1c. the mode may end now.
    virtual UBOOL CanChange(UStateAbstractAttack* State) const { return 1; }
    // +0x20. every update while the state has no goals.
    virtual void Update(UStateAbstractAttack* State, FLOAT DeltaTime) {}
    // +0x24
    virtual const TCHAR* GetName() const = 0;
    // +0x28. the mask bit the state's decision returns.
    virtual INT GetId() const = 0;
};

// the mode for a decision's id (0x00217821), null if there is none.
FMoveMode* GetMoveMode(INT Id);
