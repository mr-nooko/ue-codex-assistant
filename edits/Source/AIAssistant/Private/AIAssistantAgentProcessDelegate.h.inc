// The 5.8 browser binds this native object into every frame. The official page sees
// window.ue.aiassistantagentprocess through a main-frame wrapper. Each native call
// also requires the current document's capability and an allowed top-level URL.
	void Environment(const FString& Key, const FString& RequestId);
	void Open(const FString& Key, const FString& RequestId);
	void Write(const FString& Key, const FString& ChannelId, const FString& Payload);
	void Close(const FString& Key, const FString& ChannelId);
	UFUNCTION(BlueprintCallable, Category = "AgentProcess", meta = (BlueprintInternalUseOnly))
	void SelectAgent(const FString& Key, const FString& Id);
	UFUNCTION(BlueprintCallable, Category = "AgentProcess", meta = (BlueprintInternalUseOnly))
	void PickerReady(const FString& Key, const FString& Id);
public:
	FString PageKey;
	TFunction<void(const FString&)> OnAgentSelected;
	TFunction<void(const FString&)> OnPickerReady;
private:
	bool AcceptKey(const FString& Key) const { return !PageKey.IsEmpty() && PageKey == Key && IsShowingAllowedPage(); }

