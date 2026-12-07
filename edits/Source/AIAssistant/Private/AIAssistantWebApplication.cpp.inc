		if (OnAssistantText && Message.MessageRole == EMessageRole::Agent)
		{
			for (const FMessageContent& Item : Message.MessageContent)
			{
				if (const auto* Text = Item.Content.TryGet<FTextMessageContent>(); Text && Item.bVisibleToUser)
				{
					OnAssistantText(Text->Text);
				}
}
