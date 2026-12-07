	struct FAssistantUserPreferences : public FJsonSerializable
	{
		// The 5.9 frontend calls this setting "Ask".
		FString ToolAccessMode = TEXT("none");

		BEGIN_JSON_SERIALIZER
			JSON_SERIALIZE("toolAccessMode", ToolAccessMode);
		END_JSON_SERIALIZER
	};

		FString ProjectId;
		FAssistantUserPreferences UserPreferences;
			JSON_SERIALIZE("projectId", ProjectId);
			JSON_SERIALIZE_OBJECT_SERIALIZABLE("userPreferences", UserPreferences);
