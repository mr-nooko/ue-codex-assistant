
#include "AssetRegistry/AssetData.h"
#include "ContentBrowserDataDragDropOp.h"
#include "ContentBrowserItem.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
	TOptional<TArray<FAssistantAssetRef>> GetDroppedAssets(const FDragDropEvent& DragDropEvent)
	{
		TArray<FAssetData> AssetData;
		if (TSharedPtr<FContentBrowserDataDragDropOp> ContentOperation = DragDropEvent.GetOperationAs<FContentBrowserDataDragDropOp>())
		{
			for (const FContentBrowserItem& Item : ContentOperation->GetDraggedFiles())
			{
				FAssetData Data;
				if (Item.Legacy_TryGetAssetData(Data))
				{
					AssetData.Add(MoveTemp(Data));
				}
			}
		}
		else if (TSharedPtr<FAssetDragDropOp> AssetOperation = DragDropEvent.GetOperationAs<FAssetDragDropOp>())
		{
			AssetData = AssetOperation->GetAssets();
		}
		else
		{
			return TOptional<TArray<FAssistantAssetRef>>();
		}

		TArray<FAssistantAssetRef> Assets;
		Assets.Reserve(AssetData.Num());
		for (const FAssetData& Data : AssetData)
		{
			FAssistantAssetRef& Asset = Assets.AddDefaulted_GetRef();
			Asset.Name = Data.AssetName.ToString();
			Asset.Path = Data.GetSoftObjectPath().ToString();
			Asset.AssetType = Data.AssetClassPath.GetAssetName().ToString();
		}
		return Assets;
}
	return GetDroppedAssets(DragDropEvent).IsSet() ? FReply::Handled() : FReply::Unhandled();
	TOptional<TArray<FAssistantAssetRef>> Assets = GetDroppedAssets(DragDropEvent);
	const bool bEditable = Assets->Num() == 1 && (*Assets)[0].Path.StartsWith(TEXT("/Game/"));
	PropertyEdit->SetTarget(bEditable ? FSoftObjectPath((*Assets)[0].Path) : FSoftObjectPath());
	if (PropertyRequest) { PropertyRequest->SetText(FText::GetEmpty()); }
FReply SAIAssistantWebBrowser::RequestPropertyEdit()
{
	const FString Request = PropertyRequest->GetText().ToString().TrimStartAndEnd();
	const FString Context = PropertyEdit->Begin(Request);
	if (!Context.IsEmpty()) { AddUserMessageToConversation(Request, Context); }
	return FReply::Handled();
}
			if (CodexDelegate && Request.bIsMainFrame) { ResetCodexPage(); }
			bPublishAgentList = true;
	StartCodexBridge();
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(4, 2)
			[
				SNew(SButton)
				.Visibility_Lambda([this]() { return CodexDelegate ? EVisibility::Visible : EVisibility::Collapsed; })
				.IsEnabled_Lambda([this]() { return IsCodexPage() && !PageKey.IsEmpty(); })
				.Text_Lambda([this]() { return CodexHost ? LOCTEXT("SwitchEpic", "切换到 Epic 助手") : LOCTEXT("SwitchCodex", "连接 Codex"); })
				.OnClicked_Lambda([this]() { SelectCodexAgent(CodexHost ? TEXT("eda") : TEXT("codex")); return FReply::Handled(); })
			]
			+ SVerticalBox::Slot().FillHeight(1)[WebBrowserOrWebConnectionSwitcherWidget.ToSharedRef()]
			+ SVerticalBox::Slot().AutoHeight().Padding(4)
			[
				SNew(SVerticalBox)
				.Visibility_Lambda([this]() { return CodexHost || PropertyEdit->Target.IsNull() ? EVisibility::Collapsed : EVisibility::Visible; })
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text_Lambda([this]() {
						return FText::FromString(PropertyEdit->Status.IsEmpty() ? PropertyEdit->Target.ToString() : PropertyEdit->Status);
					})
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SAssignNew(PropertyRequest, SEditableTextBox)
						.HintText(LOCTEXT("PropertyRequest", "描述要修改的一项布尔或数值属性"))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton).Text(LOCTEXT("RequestPropertyEdit", "生成改动"))
						.IsEnabled_Lambda([this]() { return PropertyRequest && !PropertyRequest->GetText().IsEmpty() && GetConnectionState() == SAIAssistantWebConnectionWidget::EConnectionState::Connected; })
						.OnClicked(this, &SAIAssistantWebBrowser::RequestPropertyEdit)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton).Text(LOCTEXT("ApplyPropertyEdit", "应用"))
						.IsEnabled_Lambda([this]() { return PropertyEdit->HasProposal(); })
						.OnClicked_Lambda([this]() { PropertyEdit->Apply(); return FReply::Handled(); })
					]
				]
			]
	CodexHost.Reset();
	ReleaseCodexRouter();
	CodexDelegate.Reset();
		MaybeWebApplication->OnAssistantText = [WeakEdit = PropertyEdit.ToWeakPtr()](const FString& Text)
		{
			if (Text.Contains(TEXT("<ue-edit>")))
			{
				AsyncTask(ENamedThreads::GameThread, [WeakEdit, Text]()
				{
					if (auto Edit = WeakEdit.Pin()) { Edit->Receive(Text); }
				});
			}
		};
