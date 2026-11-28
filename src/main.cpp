// Divine Intervention
//
// DivineIntervention.esp adds a "Divine Intervention" spell (Alteration,
// Apprentice), its spell tome and a scroll. The spell looks and sounds like
// Oakflesh in the hand. Casting either one teleports the
// player to the city of the hold they're in, at the spot fast travel would use.
// This plugin does the teleport and stocks the tome and scrolls at the court
// wizards' and College of Winterhold spell vendors.

namespace
{
	constexpr std::string_view kPluginFile = "DivineIntervention.esp";
	constexpr RE::FormID       kSpellID = 0x801;
	constexpr RE::FormID       kScrollID = 0x802;
	constexpr RE::FormID       kTomeID = 0x803;

	// Skyrim.esm models to borrow.
	constexpr RE::FormID kScrollModel = 0xA449D;  // ParalyzeScroll
	constexpr RE::FormID kTomeModel = 0xA26E5;    // SpellTomeTelekinesis
	constexpr RE::FormID kOakflesh = 0x5AD5C;     // spell whose look the effect borrows

	struct Destination
	{
		std::string_view holdFile;
		RE::FormID       hold;
		std::string_view markerFile;
		RE::FormID       marker;
		std::string_view city;
	};

	// Hold location -> the city's map marker (where fast travel puts you).
	constexpr Destination kDestinations[] = {
		{ "Skyrim.esm", 0x16772, "Skyrim.esm", 0x162CE, "Whiterun" },
		{ "Skyrim.esm", 0x16770, "Skyrim.esm", 0x4D0F4, "Solitude" },
		{ "Skyrim.esm", 0x1676F, "Skyrim.esm", 0x17760, "Falkreath" },
		{ "Skyrim.esm", 0x1676E, "Skyrim.esm", 0x177B0, "Morthal" },
		{ "Skyrim.esm", 0x1676D, "Skyrim.esm", 0x1773A, "Dawnstar" },
		{ "Skyrim.esm", 0x1676C, "Skyrim.esm", 0x1C390, "Riften" },
		{ "Skyrim.esm", 0x1676B, "Skyrim.esm", 0x177EF, "Winterhold" },
		{ "Skyrim.esm", 0x1676A, "Skyrim.esm", 0x38436, "Windhelm" },
		{ "Skyrim.esm", 0x16769, "Skyrim.esm", 0x1C38A, "Markarth" },
		{ "Dragonborn.esm", 0x16E2A, "Dragonborn.esm", 0x143DC, "Raven Rock" },
	};

	struct Vendor
	{
		std::string_view file;
		RE::FormID       chest;
	};

	// Merchant chests of spell vendors.
	constexpr Vendor kVendors[] = {
		{ "Skyrim.esm", 0xA298A },      // Farengar, Whiterun
		{ "Skyrim.esm", 0xA2989 },      // Sybille Stentor, Solitude
		{ "Skyrim.esm", 0xA2988 },      // Wylandriah, Riften
		{ "Skyrim.esm", 0xA2987 },      // Madena, Dawnstar
		{ "Skyrim.esm", 0x9DA56 },      // Falion, Morthal
		{ "Skyrim.esm", 0xA3F1B },      // Wuunferth, Windhelm
		{ "Skyrim.esm", 0x9438A },      // Calcelmo, Markarth
		{ "Skyrim.esm", 0x98BA4 },      // Tolfdir, College of Winterhold
		{ "Dragonborn.esm", 0x177C0 },  // Talvas, Tel Mithryn
	};
	constexpr std::int32_t kScrollsPerVendor = 2;

	RE::SpellItem*  g_spell = nullptr;
	RE::ScrollItem* g_scroll = nullptr;

	void SetupLog()
	{
		auto dir = SKSE::log::log_directory();
		if (!dir) {
			return;
		}
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*dir / "DivineIntervention.log").string(), true);
		auto logger = std::make_shared<spdlog::logger>("log", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] %v");
	}

	void Notify(const std::string& a_text)
	{
		RE::SendHUDMessage::ShowHUDMessage(a_text.c_str());
	}

	const Destination* FindDestination(RE::BGSLocation* a_location)
	{
		auto dataHandler = RE::TESDataHandler::GetSingleton();
		// Walk up from the current location (e.g. Dragonsreach -> Whiterun -> Whiterun Hold).
		for (int depth = 0; a_location && depth < 16; ++depth, a_location = a_location->parentLoc) {
			for (const auto& dest : kDestinations) {
				if (a_location->GetFormID() == dataHandler->LookupFormID(dest.hold, dest.holdFile)) {
					return &dest;
				}
			}
		}
		return nullptr;
	}

	void Intervene(bool a_fromScroll)
	{
		auto player = RE::PlayerCharacter::GetSingleton();
		const auto* dest = FindDestination(player->GetCurrentLocation());
		auto marker = dest ? RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectREFR>(dest->marker, dest->markerFile) : nullptr;
		if (!marker) {
			Notify("The Divines cannot reach you here.");
			if (a_fromScroll && g_scroll) {
				player->AddObjectToContainer(g_scroll, nullptr, 1, nullptr);  // don't waste the scroll
			}
			spdlog::info("No hold city found for location {:08X}", player->GetCurrentLocation() ? player->GetCurrentLocation()->GetFormID() : 0);
			return;
		}
		player->MoveTo(marker);
		Notify(std::format("The Divines carry you to {}.", dest->city));
		spdlog::info("Teleported to {}", dest->city);
	}

	class EventHandler : public RE::BSTEventSink<RE::TESSpellCastEvent>
	{
	public:
		static EventHandler* GetSingleton()
		{
			static EventHandler singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
		{
			if (!a_event || !a_event->object || !a_event->object->IsPlayerRef()) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const bool isSpell = g_spell && a_event->spell == g_spell->GetFormID();
			const bool isScroll = g_scroll && a_event->spell == g_scroll->GetFormID();
			if (isSpell || isScroll) {
				SKSE::GetTaskInterface()->AddTask([isScroll]() { Intervene(isScroll); });
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void CopyModel(RE::TESForm* a_to, RE::FormID a_fromID)
	{
		auto from = RE::TESDataHandler::GetSingleton()->LookupForm(a_fromID, "Skyrim.esm");
		auto dst = a_to ? a_to->As<RE::TESModelTextureSwap>() : nullptr;
		auto src = from ? from->As<RE::TESModelTextureSwap>() : nullptr;
		if (dst && src) {
			dst->CopyComponent(src);
		}
	}

	// Gives the spell Oakflesh's hand glow, casting sounds, light and hit effect.
	void CopyVisuals(RE::SpellItem* a_spell)
	{
		auto oakflesh = RE::TESDataHandler::GetSingleton()->LookupForm<RE::SpellItem>(kOakflesh, "Skyrim.esm");
		auto from = oakflesh && !oakflesh->effects.empty() && oakflesh->effects[0] ? oakflesh->effects[0]->baseEffect : nullptr;
		auto to = !a_spell->effects.empty() && a_spell->effects[0] ? a_spell->effects[0]->baseEffect : nullptr;
		if (!from || !to) {
			spdlog::warn("Couldn't copy Oakflesh's visuals");
			return;
		}
		auto&       dst = to->data;
		const auto& src = from->data;
		dst.light = src.light;
		dst.effectShader = src.effectShader;
		dst.enchantShader = src.enchantShader;
		dst.castingArt = src.castingArt;
		dst.hitEffectArt = src.hitEffectArt;
		dst.impactDataSet = src.impactDataSet;
		dst.dualCastData = src.dualCastData;
		dst.dualCastScale = src.dualCastScale;
		dst.enchantEffectArt = src.enchantEffectArt;
		dst.imageSpaceMod = src.imageSpaceMod;
		dst.castingSoundLevel = src.castingSoundLevel;
		to->effectSounds = from->effectSounds;
		spdlog::info("Copied visuals from {} [{:08X}]", from->GetName(), from->GetFormID());
	}

	void OnDataLoaded()
	{
		auto dataHandler = RE::TESDataHandler::GetSingleton();
		g_spell = dataHandler->LookupForm<RE::SpellItem>(kSpellID, kPluginFile);
		g_scroll = dataHandler->LookupForm<RE::ScrollItem>(kScrollID, kPluginFile);
		auto tome = dataHandler->LookupForm<RE::TESObjectBOOK>(kTomeID, kPluginFile);
		if (!g_spell || !g_scroll || !tome) {
			spdlog::error("{} is not loaded; Divine Intervention won't work", kPluginFile);
			return;
		}
		CopyModel(g_scroll, kScrollModel);
		CopyModel(tome, kTomeModel);
		CopyVisuals(g_spell);

		for (const auto& vendor : kVendors) {
			auto chest = dataHandler->LookupForm<RE::TESObjectCONT>(vendor.chest, vendor.file);
			if (!chest) {
				continue;  // e.g. Dragonborn not installed
			}
			chest->AddObjectToContainer(tome, 1, nullptr);
			chest->AddObjectToContainer(g_scroll, kScrollsPerVendor, nullptr);
			spdlog::info("Stocked vendor chest {:08X}", chest->GetFormID());
		}

		RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESSpellCastEvent>(EventHandler::GetSingleton());
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
			OnDataLoaded();
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SetupLog();
	SKSE::Init(a_skse);
	spdlog::info("Divine Intervention loaded");
	if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
		spdlog::error("Failed to register message listener");
		return false;
	}
	return true;
}
