#pragma once

#include "public.sdk/source/vst/vsteditcontroller.h"

namespace Steinberg
{
class MBPMultiBusProbeController final : public Vst::EditController
{
public:
    static FUnknown* createInstance(void*)
    {
        return static_cast<Vst::IEditController*>(new MBPMultiBusProbeController());
    }
};
}
