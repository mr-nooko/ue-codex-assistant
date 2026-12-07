#include "AssistantAssetPropertyEdit.h"
#include "AIAssistantAgentProcessHost.h"
#include "AIAssistantAgentProcessDelegate.h"
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

	friend class FAssistantProposalLiveTest;
	friend class FAssistantCodexConversationTest;
	void StartCodexBridge();
	void SelectCodexAgent(const FString& Id);
	bool IsCodexPage() const;
	void ResetCodexPage();
	TOptional<FString> GetCodexEditorServer();
	void ReleaseCodexRouter();
	TSharedPtr<class IHttpRouter> CodexRouter;
	FDelegateHandle CodexRouterHandle;
	FString CodexRequestTag;
	TUniquePtr<UE::AIAssistant::FAgentProcessDelegateOwner> CodexDelegate;
	TUniquePtr<UE::AIAssistant::FAgentProcessHost> CodexHost;
	UE::AIAssistant::FConfig CodexConfig;
	FString PageKey;
	bool bPublishAgentList = true;

	TSharedPtr<FAssistantAssetPropertyEdit> PropertyEdit = MakeShared<FAssistantAssetPropertyEdit>();
	TSharedPtr<class SEditableTextBox> PropertyRequest;
	FReply RequestPropertyEdit();
