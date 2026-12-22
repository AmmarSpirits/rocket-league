#include "SlipTypes.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Modules/ModuleManager.h"
#include "PipelineStateCache.h"

DEFINE_LOG_CATEGORY(LogSlip);

class FSlipstrikeModule : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override
	{
#if !WITH_EDITOR
		// During the first session shader pipelines are still being compiled in the background. The engine would finish all of
		// them before the process ends, long after the window is gone. By now everything is saved, so end at once instead.
		FCoreDelegates::OnEnginePreExit.AddLambda([] {
			if (PipelineStateCache::NumActivePrecacheRequests() == 0) return;
			if (GConfig) GConfig->Flush(false);
			FPlatformMisc::RequestExit(true);
		});
#endif
	}
};
IMPLEMENT_PRIMARY_GAME_MODULE(FSlipstrikeModule, Slipstrike, "Slipstrike");
