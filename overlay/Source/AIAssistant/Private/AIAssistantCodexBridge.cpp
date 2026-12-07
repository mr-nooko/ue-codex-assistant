#include "AIAssistantWebBrowser.h"
#include "AIAssistantLog.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/MessageDialog.h"
#include "IModelContextProtocolModule.h"
#include "ModelContextProtocolServer.h"
#include "ModelContextProtocolSettings.h"
#include "HttpServerModule.h"
#include "IHttpRouter.h"
#include "ScopedTransaction.h"
#include "Materials/Material.h"
#include "Materials/MaterialFunction.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include <winsock2.h>
#include <iphlpapi.h>
#endif

using namespace UE::AIAssistant;

namespace
{
	// 5.8's material editing library mutates the expression collection directly.
	// Its owning editor-data UObject must be recorded before changing that array.
	void RecordMaterialCollection(const FJsonObject& Call, const FString& Operation)
	{
		if (Operation != TEXT("add_expression") && Operation != TEXT("delete_expression") && Operation != TEXT("delete_unused_expressions")) { return; }
		FString Toolset, RefPath;
		const TSharedPtr<FJsonObject>* Args;
		const TSharedPtr<FJsonObject>* Ref;
		if (!Call.TryGetStringField(TEXT("toolset_name"), Toolset) || Toolset != TEXT("editor_toolset.toolsets.material.MaterialTools")
			|| !Call.TryGetObjectField(TEXT("arguments"), Args) ||
			(!(*Args)->TryGetObjectField(TEXT("material_or_function"), Ref) && !(*Args)->TryGetObjectField(TEXT("material"), Ref)) ||
			!(*Ref)->TryGetStringField(TEXT("refPath"), RefPath)) { return; }
		UObject* Asset = FSoftObjectPath(RefPath).ResolveObject();
		UObject* EditorData = nullptr;
		if (UMaterial* Mat = Cast<UMaterial>(Asset)) { EditorData = Mat->GetEditorOnlyData(); }
		else if (UMaterialFunction* Function = Cast<UMaterialFunction>(Asset)) { EditorData = Function->GetEditorOnlyData(); }
		if (EditorData)
		{
			Asset->Modify(false);
			EditorData->SetFlags(RF_Transactional);
			EditorData->Modify(false);
		}
	}

	bool AllowedDocument(FString Url)
	{
		int32 End;
		if (Url.FindChar(TEXT('#'), End)) { Url.LeftInline(End); }
		if (Url.FindChar(TEXT('?'), End)) { Url.LeftInline(End); }
		Url.RemoveFromEnd(TEXT("/"));
		const FString Root(TEXT("https://dev.epicgames.com/embed-view/assistant"));
		if (Url == Root) { return true; }
		if (!Url.StartsWith(Root + TEXT("/"), ESearchCase::CaseSensitive)) { return false; }
		const FString Route = Url.Mid(Root.Len() + 1);
		for (const TCHAR C : Route)
		{
			if (!FChar::IsAlnum(C) && C != TCHAR('-') && C != TCHAR('_') && C != TCHAR('/')) { return false; }
		}
		return true;
	}

}

void SAIAssistantWebBrowser::ReleaseCodexRouter()
{
	if (CodexRouter && CodexRouterHandle.IsValid()) { CodexRouter->UnregisterRequestPreprocessor(CodexRouterHandle); }
	CodexRouterHandle.Reset();
	CodexRouter.Reset();
	CodexRequestTag.Reset();
}

TOptional<FString> SAIAssistantWebBrowser::GetCodexEditorServer()
{
	IModelContextProtocolModule* Module = IModelContextProtocolModule::Get();
	const FModelContextProtocolServer* Server = Module ? Module->GetServer() : nullptr;
	if (!Server || !Server->IsServerRunning()) { return {}; }
	const uint32 Port = Server->GetServerPort();
#if PLATFORM_WINDOWS
	// A 5.8 HTTP router may exist even when another editor already owns the socket.
	DWORD Size = 0;
	GetExtendedTcpTable(nullptr, &Size, false, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
	if (!Size) { return {}; }
	TArray<uint8> Rows;
	Rows.SetNumUninitialized(Size);
	if (GetExtendedTcpTable(Rows.GetData(), &Size, false, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) != NO_ERROR) { return {}; }
	const auto* Table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(Rows.GetData());
	bool bOwnListener = false;
	for (DWORD I = 0; I < Table->dwNumEntries; ++I)
	{
		const auto& Row = Table->table[I];
		const uint16 P = static_cast<uint16>(Row.dwLocalPort);
		if (static_cast<uint16>((P >> 8) | (P << 8)) != Port) { continue; }
		if (Row.dwOwningPid != FPlatformProcess::GetCurrentProcessId()) { return {}; }
		bOwnListener = true;
	}
	if (!bOwnListener) { return {}; }
#endif
	const FString Path = UE::ModelContextProtocol::GetServerUrlPath();
	const auto Router = FHttpServerModule::Get().GetHttpRouter(Port);
	if (!Router) { return {}; }
	if (CodexRouter != Router)
	{
		ReleaseCodexRouter();
		CodexRouter = Router;
		CodexRequestTag = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		CodexRouterHandle = Router->RegisterRequestPreprocessor(FHttpRequestHandler::CreateLambda(
			[WeakRouter = Router.ToWeakPtr(), Tag = CodexRequestTag, Path](const FHttpServerRequest& Request, const FHttpResultCallback& Complete)
			{
				static const FString Header(TEXT("x-ue-codex-window"));
				const auto* Id = Request.Headers.Find(Header);
				if (!IsInGameThread() || Request.Verb != EHttpServerRequestVerbs::VERB_POST || Request.RelativePath.GetPath() != Path ||
					!Id || Id->Num() != 1 || (*Id)[0] != Tag || Request.Body.IsEmpty()) { return false; }
				const auto Body = StringCast<TCHAR>(reinterpret_cast<const UTF8CHAR*>(Request.Body.GetData()), Request.Body.Num());
				TSharedPtr<FJsonObject> Json;
				FString Method;
				if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Body.Length(), Body.Get())), Json) ||
					!Json || !Json->TryGetStringField(TEXT("method"), Method) || Method != TEXT("tools/call")) { return false; }
				const TSharedPtr<FJsonObject>* Params;
				FString Operation;
				const TSharedPtr<FJsonObject>* Call = nullptr;
				if (Json->TryGetObjectField(TEXT("params"), Params))
				{
					(*Params)->TryGetStringField(TEXT("name"), Operation);
					if (Operation == TEXT("list_toolsets") || Operation == TEXT("describe_toolset")) { return false; }
					if (Operation == TEXT("call_tool") && (*Params)->TryGetObjectField(TEXT("arguments"), Call))
					{
						(*Call)->TryGetStringField(TEXT("tool_name"), Operation);
					}
				}
				const auto LiveRouter = WeakRouter.Pin();
				if (!LiveRouter) { return false; }
				const auto Forward = MakeShared<FHttpServerRequest>(Request);
				Forward->Headers.Remove(Header);
				// Capture only synchronous changes during this window's own tool call.
				const FScopedTransaction Tx(FText::Format(NSLOCTEXT("AIAssistant","CodexNamedToolEdit","Codex: {0}"), FText::FromString(Operation)));
				if (Call && Call->IsValid()) { RecordMaterialCollection(**Call, Operation); }
				const FDelegateHandle BeforeEdit = FCoreUObjectDelegates::OnPreObjectPropertyChanged.AddLambda(
					[](UObject* Object, const FEditPropertyChain&)
					{
						if (Object && Object->HasAnyFlags(RF_Transactional)) { Object->Modify(); }
					});
				const bool bHandled = LiveRouter->Query(Forward, Complete);
				FCoreUObjectDelegates::OnPreObjectPropertyChanged.Remove(BeforeEdit);
				return bHandled;
			}));
	}
	FString Json;
	const auto Writer = TJsonWriterFactory<>::Create(&Json);
	Writer->WriteArrayStart();
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("name"), TEXT("unreal-editor"));
	Writer->WriteValue(TEXT("type"), TEXT("http"));
	Writer->WriteValue(TEXT("url"), FString::Printf(TEXT("http://127.0.0.1:%u%s"), Port, *UE::ModelContextProtocol::GetServerUrlPath()));
	Writer->WriteArrayStart(TEXT("headers"));
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("name"), TEXT("x-ue-codex-window"));
	Writer->WriteValue(TEXT("value"), CodexRequestTag);
	Writer->WriteObjectEnd();
	Writer->WriteArrayEnd();
	Writer->WriteObjectEnd();
	Writer->WriteArrayEnd();
	Writer->Close();
	return Json;
}

bool SAIAssistantWebBrowser::IsCodexPage() const
{
	return WebBrowserWidget && AllowedDocument(WebBrowserWidget->GetUrl());
}

void SAIAssistantWebBrowser::ResetCodexPage()
{
	CodexHost.Reset();
	ReleaseCodexRouter();
	PageKey.Reset();
	bPublishAgentList = true;
	if (CodexDelegate) { CodexDelegate->Get().PageKey.Reset(); }
}

void SAIAssistantWebBrowser::SelectCodexAgent(const FString& Id)
{
	if (!IsCodexPage() || !CodexDelegate || !CodexConfig.Agent.IsSet()) { return; }
	bPublishAgentList = true;
	if (Id == TEXT("codex") && !CodexHost)
	{
		if (FMessageDialog::Open(EAppMsgType::YesNo, FText::Format(
			NSLOCTEXT("AIAssistant","ApproveLocalCodex","连接 Codex 到当前工程？\n{0}\n{1}"),
			FText::FromString(CodexConfig.Agent->Command), FText::FromString(CodexConfig.Agent->Arguments.Last()))) != EAppReturnType::Yes) { return; }
		CodexHost = MakeUnique<FAgentProcessHost>(*this, CodexDelegate->Get(), CodexConfig, &LaunchAgentProcess, CurrentConfig->OnPreExit(), [this]() { return GetCodexEditorServer(); });
	}
	else if (Id == TEXT("eda") && CodexHost)
	{
		CodexHost->EndAllChannels();
		CodexHost.Reset();
		ReleaseCodexRouter();
	}
}

void SAIAssistantWebBrowser::StartCodexBridge()
{
	FString Node = FPlatformMisc::GetEnvironmentVariable(TEXT("UE_CODEX_ACP_NODE"));
	FString Entry = FPlatformMisc::GetEnvironmentVariable(TEXT("UE_CODEX_ACP_ENTRY"));
	if (Entry.IsEmpty())
	{
		Entry = FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("APPDATA")), TEXT("npm/node_modules/@agentclientprotocol/codex-acp/dist/index.js"));
	}
	if (Node.IsEmpty())
	{
		TArray<FString> Folders;
		FPlatformMisc::GetEnvironmentVariable(TEXT("PATH")).ParseIntoArray(Folders, TEXT(";"), true);
		for (const FString& Folder : Folders)
		{
			const FString Candidate = FPaths::Combine(Folder.TrimQuotes(), TEXT("node.exe"));
			if (!FPaths::IsRelative(Candidate) && !FPaths::IsUnderDirectory(Candidate, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir())) && FPaths::FileExists(Candidate))
			{ Node = Candidate; break; }
		}
	}
	if (Node.IsEmpty() || Entry.IsEmpty() || FPaths::IsRelative(Node) || FPaths::IsRelative(Entry) ||
		!FPaths::FileExists(Node) || !FPaths::FileExists(Entry)) { return; }
	FAgentConfig Agent;
	Agent.Command = Node;
	const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("AIAssistant"));
	if (!Plugin) { return; }
	Agent.Arguments.Add(FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir() / TEXT("Resources/CodexAcpLauncher.cjs")));
	Agent.Arguments.Add(Entry);
	CodexConfig.Agent = MoveTemp(Agent);
	CodexDelegate = MakeUnique<FAgentProcessDelegateOwner>(*this, [this]() { return IsCodexPage(); }, CurrentConfig->OnPreExit());
	auto& Delegate = CodexDelegate->Get();
	Delegate.OnAgentSelected = [this](const FString& Id) { SelectCodexAgent(Id); };
	Delegate.OnPickerReady = [this](const FString& Id) { bPublishAgentList = Id != (CodexHost ? TEXT("codex") : TEXT("eda")); };
	RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
	{
		if (!IsCodexPage()) { if (!PageKey.IsEmpty()) { ResetCodexPage(); } return EActiveTimerReturnType::Continue; }
		if (!bPublishAgentList) { return EActiveTimerReturnType::Continue; }
		if (PageKey.IsEmpty())
		{
			PageKey = FGuid::NewGuid().ToString(EGuidFormats::Digits);
			CodexDelegate->Get().PageKey = PageKey;
		}
		// 5.8 binds UObjects in every frame. Only a trusted top-level document receives this
		// capability, through ExecuteJavaScript. The native entry points also check it on every call.
		const TCHAR* Script = TEXT(R"JS(
(() => {
 if (window !== window.top || location.origin !== 'https://dev.epicgames.com' ||
     !/^\/embed-view\/assistant(?:\/[\w/-]*)?$/.test(location.pathname)) return;
 const ue=window.ue, api=window.eda;
 if (!ue?.assistantnativechannel || !api?.registerOnAgentSelect || !api?.setAvailableAgents) return;
 const native=ue.assistantnativechannel, key='__PAGE_KEY__', selected='__SELECTED_AGENT__';
 if (window.__ue58CodexPicker?.key !== key) {
   if (window.__ue58CodexPicker) api.unregisterOnAgentSelect?.(window.__ue58CodexPicker.handle);
   const bridge={
     environment:id=>native.environment(key,id),
     open:id=>native.open(key,id),
     write:(id,payload)=>native.write(key,id,payload),
     close:id=>native.close(key,id)
   };
   Object.defineProperty(ue,'aiassistantagentprocess',{value:bridge,configurable:true});
   const picker={selected:null,key};
   picker.handle=api.registerOnAgentSelect(o=>native.selectagent(key,o.id));
   window.__ue58CodexPicker=picker;
 }
 const picker=window.__ue58CodexPicker;
 if (picker.selected!==selected) {
   api.setAvailableAgents({agents:[{id:'eda',label:'Epic Developer Assistant',kind:'eda',selectable:true},
      {id:'codex',label:'Codex',kind:'acp',selectable:true}],selectedId:selected,requestedAgentId:selected});
   picker.selected=selected;
 }
 native.pickerready(key,selected);
})()
)JS");
		ExecuteJavaScript(FString(Script).Replace(TEXT("__PAGE_KEY__"), *PageKey)
			.Replace(TEXT("__SELECTED_AGENT__"), CodexHost ? TEXT("codex") : TEXT("eda")));
		return EActiveTimerReturnType::Continue;
	}));
}

