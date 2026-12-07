#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

// A proposal can affect only the single dropped asset, and only after Apply.
class FAssistantAssetPropertyEdit
{
public:
	void SetTarget(FSoftObjectPath InTarget);
	FString Begin(const FString& Request);
	void Receive(const FString& Reply);
	bool Apply();

	FSoftObjectPath Target;
	FString Status;
	bool HasProposal() const { return !PendingProperty.IsNone(); }

private:
	FString RequestId;
	TMap<FName, double> OriginalValues;
	FName PendingProperty;
	double ProposedValue = 0;
};
