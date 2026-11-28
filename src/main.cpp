// Divine Intervention
//
// DivineIntervention.esp adds a "Divine Intervention" spell (Alteration,
// Apprentice), its spell tome and a scroll. The spell looks and sounds like
// Oakflesh in the hand.
//
// Where it takes you, in order:
//  1. If a faith add-on (Wintersun / Trua integration) has set the
//     DI_WorshippedDivine global, the nearest shrine of that Divine.
//  2. With the MCM set to "Nearest shrine", the nearest shrine of any Divine.
//  3. Otherwise a shrine in the capital of the hold you're in, preferring the
//     Divine you worship (best guess from your active effects), else any.
//  4. If that city has no shrine, its gates (where fast travel would put you).
//
// This plugin also stocks the tome and scrolls at the court wizards' and
// College of Winterhold spell vendors.

#include "Shrines.h"

namespace
{
	constexpr std::string_view kPluginFile = "DivineIntervention.esp";
	constexpr RE::FormID       kSpellID = 0x801;
	constexpr RE::FormID       kScrollID = 0x802;
	constexpr RE::FormID       kTomeID = 0x803;
	constexpr RE::FormID       kModeGlobal = 0x804;      // 0 = shrine in the hold's capital, 1 = nearest shrine
	constexpr RE::FormID       kWorshipGlobal = 0x805;   // set by a faith add-on: 0 = none, 1-9 = Akatosh..Zenithar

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
		RE::FormID       cityLocation;  // in markerFile
		std::string_view city;
	};

	// Hold location -> the city's map marker (where fast travel puts you).
	constexpr Destination kDestinations[] = {
		{ "Skyrim.esm", 0x16772, "Skyrim.esm", 0x162CE, 0x18A56, "Whiterun" },
		{ "Skyrim.esm", 0x16770, "Skyrim.esm", 0x4D0F4, 0x18A5A, "Solitude" },
		{ "Skyrim.esm", 0x1676F, "Skyrim.esm", 0x17760, 0x18A49, "Falkreath" },
		{ "Skyrim.esm", 0x1676E, "Skyrim.esm", 0x177B0, 0x18A53, "Morthal" },
		{ "Skyrim.esm", 0x1676D, "Skyrim.esm", 0x1773A, 0x18A50, "Dawnstar" },
		{ "Skyrim.esm", 0x1676C, "Skyrim.esm", 0x1C390, 0x18A58, "Riften" },
		{ "Skyrim.esm", 0x1676B, "Skyrim.esm", 0x177EF, 0x18A51, "Winterhold" },
		{ "Skyrim.esm", 0x1676A, "Skyrim.esm", 0x38436, 0x18A57, "Windhelm" },
		{ "Skyrim.esm", 0x16769, "Skyrim.esm", 0x1C38A, 0x18A59, "Markarth" },
		{ "Dragonborn.esm", 0x16E2A, "Dragonborn.esm", 0x143DC, 0x143B9, "Raven Rock" },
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
	RE::TESGlobal*  g_mode = nullptr;
	RE::TESGlobal*  g_worship = nullptr;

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

	// The Divine a faith add-on says the player worships (the DI_WorshippedDivine global).
	std::optional<Shrines::Divine> AddonDivine()
	{
		const int value = g_worship ? static_cast<int>(g_worship->value) : 0;
		if (value < 1 || value > static_cast<int>(Shrines::Divine::kTotal)) {
			return std::nullopt;
		}
		return static_cast<Shrines::Divine>(value - 1);
	}

	void Intervene(bool a_fromScroll)
	{
		auto player = RE::PlayerCharacter::GetSingleton();

		// 1. A faith add-on knows whom you worship: the nearest shrine of that Divine.
		if (const auto worshipped = AddonDivine()) {
			if (Shrines::TeleportToNearestShrine(worshipped)) {
				Notify(std::format("{} answers your prayer.", Shrines::Name(*worshipped)));
				return;
			}
		}

		// 2. MCM: the nearest shrine of any Divine.
		if (g_mode && g_mode->value == 1.0f) {
			if (const auto divine = Shrines::TeleportToNearestShrine(std::nullopt)) {
				Notify(std::format("The Divines carry you to the nearest shrine, of {}.", Shrines::Name(*divine)));
				return;
			}
		}

		// 3. A shrine in the hold's capital, preferring the Divine you worship.
		const auto* dest = FindDestination(player->GetCurrentLocation());
		if (dest) {
			const auto city = RE::TESDataHandler::GetSingleton()->LookupFormID(dest->cityLocation, dest->markerFile);
			if (const auto divine = Shrines::TeleportToShrine(city, Shrines::WorshippedDivine())) {
				Notify(std::format("The Divines carry you to the shrine of {} in {}.", Shrines::Name(*divine), dest->city));
				return;
			}
		}

		// 4. No shrine there: the city gates.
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
		g_mode = dataHandler->LookupForm<RE::TESGlobal>(kModeGlobal, kPluginFile);
		g_worship = dataHandler->LookupForm<RE::TESGlobal>(kWorshipGlobal, kPluginFile);
		Shrines::StartScan();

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
