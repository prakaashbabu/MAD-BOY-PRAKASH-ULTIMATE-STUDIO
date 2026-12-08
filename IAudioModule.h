#pragma once
#include "../Core/IModule.h"
namespace mbp
{
class IAudioModule : public IModule
{
public:
    ~IAudioModule() override = default;
    virtual void setBypass(bool shouldBypass) = 0;
    virtual bool isBypassed() const noexcept = 0;
};
}
