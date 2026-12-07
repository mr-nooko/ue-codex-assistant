// Exercises the installed panel without sending a message or changing an asset.
#include "AIAssistant.h"
#include "AIAssistantWebBrowser.h"
#include "AIAssistantWebJavaScriptResultDelegate.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "Framework/Docking/TabManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "GameFramework/Actor.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Editor.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Modules/ModuleManager.h"
#include "Tests/AIAssistantTestFlags.h"
#include "Tests/AutomationCommon.h"
#include "Widgets/Docking/SDockTab.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAssistantAssetDropTest, "AI.Assistant.AssetDrop.LivePanel", AIAssistantTest::Flags)

bool FAssistantAssetDropTest::RunTest(const FString& Parameters)
{
	const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(FTabId(TEXT("AIAssistant")));
	const auto Browser = FModuleManager::GetModuleChecked<FAIAssistantModule>("AIAssistant").GetAIAssistantWebBrowserWidget();
	if (!TestTrue(TEXT("Original panel opened"), Tab.IsValid() && Browser.IsValid()))
	{
		return false;
	}
	AddInfo(IPluginManager::Get().FindPlugin(TEXT("AIAssistant"))->GetBaseDir());
	// Use an engine asset so a live backend never receives a project asset in this test.
	UObject* Asset = LoadObject<UObject>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Engine test asset"), Asset))
	{
		return false;
	}
	const auto Op = FAssetDragDropOp::New(FAssetData(Asset));
	const FDragDropEvent Event(FPointerEvent(), Op);
	TestTrue(TEXT("Panel accepts asset drags"), Browser->OnDragOver(FGeometry(), Event).IsEventHandled());

	struct FProbe
	{
		TStrongObjectPtr<UAIAssistantWebJavaScriptResultDelegate> Callback{NewObject<UAIAssistantWebJavaScriptResultDelegate>()};
		FString Handler;
		TFuture<UAIAssistantWebJavaScriptResultDelegate::FResult> Result;
		bool bDropped = false;
		double NextPoll = 0;
	};
	const auto Probe = MakeShared<FProbe>();
	Probe->Callback->Bind(*Browser);
	auto Pending = Probe->Callback->RegisterResultHandlerForFuture();
	Probe->Handler = Probe->Callback->FormatJavaScriptHandler(Pending.Key);
	Probe->Result = MoveTemp(Pending.Value);
	AddCommand(new FUntilCommand([this, Browser, Event, Probe, Tab]()
	{
		if (Probe->Result.IsReady())
		{
			const auto Result = Probe->Result.Get();
			TestTrue(TEXT("Dropped engine asset shown by the live frontend"), !Result.bJsonIsError && Result.Json == TEXT("true"));
			Probe->Callback->Unbind();
			Tab->RequestCloseTab();
			return true;
		}
		if (FPlatformTime::Seconds() < Probe->NextPoll)
		{
			return false;
		}
		Probe->NextPoll = FPlatformTime::Seconds() + 1;
		if (!Probe->bDropped)
		{
			Probe->bDropped = Browser->OnDrop(FGeometry(), Event).IsEventHandled();
			if (Probe->bDropped) { AddInfo(TEXT("Asset payload dispatched")); }
		}
		if (Probe->bDropped)
		{
			const FString Report = FString::Format(*Probe->Handler, {TEXT("true"), TEXT("false")});
			Browser->ExecuteJavaScript(TEXT("if (document.body?.innerText.includes('Cube')) {") + Report + TEXT("}"));
		}
		return false;
	}, [this, Probe, Tab]()
	{
		AddError(Probe->bDropped ? TEXT("Drop dispatched; Cube did not appear in the frontend.") : TEXT("Frontend did not become ready for a drop."));
		Probe->Callback->Unbind();
		Tab->RequestCloseTab();
		return true;
	}, 55.0f));
	return true;
}

#endif
