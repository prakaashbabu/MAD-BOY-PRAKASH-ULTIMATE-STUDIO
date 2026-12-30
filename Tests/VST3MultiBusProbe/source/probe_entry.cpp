#include "probe_processor.h"
#include "probe_controller.h"
#include "probe_cids.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

#define stringPluginName "MBP_VST3_MultiBus_Probe"

BEGIN_FACTORY_DEF("MAD BOY PRAKASH", "https://github.com/prakaashbabu", "")

DEF_CLASS2(INLINE_UID_FROM_FUID(kMBPMultiBusProbeProcessorUID),
           PClassInfo::kManyInstances,
           kVstAudioEffectClass,
           stringPluginName,
           Vst::kDistributable,
           MBPMultiBusProbeCategory,
           FULL_VERSION_STR,
           kVstVersionString,
           MBPMultiBusProbeProcessor::createInstance)

DEF_CLASS2(INLINE_UID_FROM_FUID(kMBPMultiBusProbeControllerUID),
           PClassInfo::kManyInstances,
           kVstComponentControllerClass,
           stringPluginName " Controller",
           0,
           "",
           FULL_VERSION_STR,
           kVstVersionString,
           MBPMultiBusProbeController::createInstance)

END_FACTORY
