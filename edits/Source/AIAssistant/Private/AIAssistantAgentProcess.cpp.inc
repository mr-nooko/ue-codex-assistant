#include "CodexProcess/BackportInteractiveProcess.h"
				const FBackportInteractiveProcessSettings& Settings) :
				Process(MakeUnique<FBackportInteractiveProcess>(Command, CommandLine, Settings))
			TUniquePtr<FBackportInteractiveProcess> Process;
		FBackportInteractiveProcessSettings Settings;
			// FBackportInteractiveProcess logs why.
