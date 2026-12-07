const FString UAIAssistantAgentProcessDelegate::Name(TEXT("assistantnativechannel"));
	PageKey.Reset();
	OnAgentSelected.Reset();
	OnPickerReady.Reset();
void UAIAssistantAgentProcessDelegate::Environment(const FString& Key, const FString& RequestId)
	if (AcceptKey(Key) && IsPageCallAllowed() && Handlers.OnEnvironment)
void UAIAssistantAgentProcessDelegate::Open(const FString& Key, const FString& RequestId)
	if (AcceptKey(Key) && IsPageCallAllowed() && Handlers.OnOpen)
void UAIAssistantAgentProcessDelegate::Write(const FString& Key, const FString& ChannelId, const FString& Payload)
	if (AcceptKey(Key) && IsPageCallAllowed() && Handlers.OnWrite)
void UAIAssistantAgentProcessDelegate::Close(const FString& Key, const FString& ChannelId)
	if (AcceptKey(Key) && IsPageCallAllowed() && Handlers.OnClose)
}

void UAIAssistantAgentProcessDelegate::SelectAgent(const FString& Key, const FString& Id)
{
	if (AcceptKey(Key) && OnAgentSelected) { OnAgentSelected(Id); }
}

void UAIAssistantAgentProcessDelegate::PickerReady(const FString& Key, const FString& Id)
{
	if (AcceptKey(Key) && OnPickerReady) { OnPickerReady(Id); }
