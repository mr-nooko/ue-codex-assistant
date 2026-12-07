#include "AssistantAssetPropertyEdit.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"

namespace
{
	UObject* EditableObject(UObject* Asset)
	{
		if (const UBlueprint* BP = Cast<UBlueprint>(Asset))
		{
			return BP->GeneratedClass ? BP->GeneratedClass->GetDefaultObject() : nullptr;
		}
		return Asset;
	}

	bool CanEdit(UObject* Object, FProperty* P)
	{
		return P && P->ArrayDim == 1 && P->HasAnyPropertyFlags(CPF_Edit)
			&& !P->HasAnyPropertyFlags(CPF_EditConst | CPF_Transient | CPF_DisableEditOnTemplate | CPF_Deprecated)
			&& (CastField<FBoolProperty>(P) || CastField<FFloatProperty>(P) || CastField<FDoubleProperty>(P) || CastField<FIntProperty>(P))
			&& Object->CanEditChange(P);
	}

	double Read(UObject* Object, FProperty* P)
	{
		const void* Value = P->ContainerPtrToValuePtr<void>(Object);
		if (const auto* B = CastField<FBoolProperty>(P)) { return B->GetPropertyValue(Value) ? 1 : 0; }
		const auto* N = CastFieldChecked<FNumericProperty>(P);
		return N->IsInteger() ? N->GetSignedIntPropertyValue(Value) : N->GetFloatingPointPropertyValue(Value);
	}

	bool InRange(FProperty* P, double Value)
	{
		if (!FMath::IsFinite(Value)) { return false; }
		if (CastField<FBoolProperty>(P)) { return Value == 0 || Value == 1; }
		if (CastField<FIntProperty>(P) && (Value < MIN_int32 || Value > MAX_int32 || Value != FMath::FloorToDouble(Value))) { return false; }
		if (CastField<FFloatProperty>(P) && FMath::Abs(Value) > MAX_flt) { return false; }
		return (!P->HasMetaData(TEXT("ClampMin")) || Value >= P->GetDoubleMetaData(TEXT("ClampMin")))
			&& (!P->HasMetaData(TEXT("ClampMax")) || Value <= P->GetDoubleMetaData(TEXT("ClampMax")));
	}
}

void FAssistantAssetPropertyEdit::SetTarget(FSoftObjectPath InTarget)
{
	Target = MoveTemp(InTarget);
	Status.Reset();
	RequestId.Reset();
	OriginalValues.Reset();
	PendingProperty = NAME_None;
}

FString FAssistantAssetPropertyEdit::Begin(const FString& Request)
{
	SetTarget(Target);
	UObject* Object = EditableObject(Target.TryLoad());
	if (!Object || Request.TrimStartAndEnd().IsEmpty()) { return {}; }
	auto Values = MakeShared<FJsonObject>();
	for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
	{
		FProperty* P = *It;
		if (!CanEdit(Object, P)) { continue; }
		const double V = Read(Object, P);
		if (!FMath::IsFinite(V)) { continue; }
		OriginalValues.Add(P->GetFName(), V);
		if (CastField<FBoolProperty>(P)) { Values->SetBoolField(P->GetName(), V != 0); }
		else { Values->SetNumberField(P->GetName(), V); }
	}
	if (OriginalValues.IsEmpty()) { Status = TEXT("该资产没有受支持的可编辑布尔或数值属性。"); return {}; }
	RequestId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	FString Json;
	FJsonSerializer::Serialize(Values, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
	Status = TEXT("等待助手提出改动");
	return FString::Printf(TEXT("Prepare a proposal for the user's request on %s. The editor will preview it and the user must click Apply. Do not call tools. ")
		TEXT("Choose ONE matching property from this JSON map of editable properties and their current values: %s. ")
		TEXT("Return a single JSON object between <ue-edit> and </ue-edit> tags, with requestId equal to %s, property equal to the exact property name, ")
		TEXT("and value equal to the proposed JSON number or boolean. If no single property matches, explain instead."), *Target.ToString(), *Json, *RequestId);
}

void FAssistantAssetPropertyEdit::Receive(const FString& Reply)
{
	if (RequestId.IsEmpty()) { return; }
	const int32 Start = Reply.Find(TEXT("<ue-edit>"));
	const int32 End = Reply.Find(TEXT("</ue-edit>"), ESearchCase::IgnoreCase, ESearchDir::FromStart, Start + 9);
	if (Start == INDEX_NONE || End < Start + 9) { return; }
	TSharedPtr<FJsonObject> Json;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Reply.Mid(Start + 9, End - Start - 9)), Json) || !Json) { return; }
	FString Id, Name;
	if (!Json->TryGetStringField(TEXT("requestId"), Id) || Id != RequestId || !Json->TryGetStringField(TEXT("property"), Name)) { return; }
	UObject* Object = EditableObject(Target.ResolveObject());
	FProperty* P = Object ? FindFProperty<FProperty>(Object->GetClass(), *Name) : nullptr;
	const double* Old = P ? OriginalValues.Find(P->GetFName()) : nullptr;
	const auto* Value = Json->Values.Find(TEXT("value"));
	if (!Old || !Value || !Value->IsValid() || !CanEdit(Object, P)) { return; }
	const bool IsBool = CastField<FBoolProperty>(P) != nullptr;
	if ((*Value)->Type != (IsBool ? EJson::Boolean : EJson::Number)) { return; }
	const double V = IsBool ? ((*Value)->AsBool() ? 1 : 0) : (*Value)->AsNumber();
	if (!InRange(P, V)) { Status = TEXT("建议值超出属性范围。"); return; }
	RequestId.Reset();
	PendingProperty = P->GetFName();
	ProposedValue = V;
	Status = FString::Printf(TEXT("%s · %s: %g → %g"), *Target.GetAssetName(), *P->GetName(), *Old, V);
}

bool FAssistantAssetPropertyEdit::Apply()
{
	if (!HasProposal()) { return false; }
	UObject* Asset = Target.ResolveObject();
	UObject* Object = EditableObject(Asset);
	FProperty* P = Object ? FindFProperty<FProperty>(Object->GetClass(), PendingProperty) : nullptr;
	const double* Old = OriginalValues.Find(PendingProperty);
	PendingProperty = NAME_None;
	if (!Old || !P || !CanEdit(Object, P) || !InRange(P, ProposedValue) || Read(Object, P) != *Old)
	{
		Status = TEXT("资产已变化，请重新生成建议。");
		return false;
	}
	FString Filename;
	if (FPackageName::DoesPackageExist(Asset->GetOutermost()->GetName(), &Filename) && IFileManager::Get().IsReadOnly(*Filename))
	{
		Status = TEXT("资产文件为只读，请先签出或取得 SVN 锁，再生成建议。");
		return false;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("AIAssistant", "ApplyAssetEdit", "Apply Assistant property edit"));
	Asset->Modify();
	if (Object != Asset) { Object->Modify(); }
	Object->PreEditChange(P);
	void* Value = P->ContainerPtrToValuePtr<void>(Object);
	if (auto* B = CastField<FBoolProperty>(P)) { B->SetPropertyValue(Value, ProposedValue != 0); }
	else if (auto* N = CastFieldChecked<FNumericProperty>(P); N->IsInteger()) { N->SetIntPropertyValue(Value, int64(ProposedValue)); }
	else { N->SetFloatingPointPropertyValue(Value, ProposedValue); }
	FPropertyChangedEvent Event(P, EPropertyChangeType::ValueSet);
	Object->PostEditChangeProperty(Event);
	if (UBlueprint* BP = Cast<UBlueprint>(Asset)) { FBlueprintEditorUtils::MarkBlueprintAsModified(BP); }
	Asset->MarkPackageDirty();
	Status = TEXT("已应用，可撤销。保存资产后生效于磁盘。");
	return true;
}
