#include "Shrines.h"

namespace Shrines
{
	namespace
	{
		constexpr std::array<std::string_view, static_cast<std::size_t>(Divine::kTotal)> kNames{
			"Akatosh", "Arkay", "Dibella", "Julianos", "Kynareth", "Mara", "Stendarr", "Talos", "Zenithar"
		};

		// Vanilla shrine activators (Skyrim.esm), by Divine. Shrines added by
		// other mods are recognised by name ("Shrine of Mara") as well.
		constexpr std::pair<RE::FormID, Divine> kVanillaShrines[] = {
			{ 0xD9883, Divine::kAkatosh },
			{ 0x71854, Divine::kArkay },
			{ 0xD9881, Divine::kDibella },
			{ 0xD9885, Divine::kJulianos },
			{ 0xD987F, Divine::kKynareth },
			{ 0xD9887, Divine::kMara },
			{ 0xD987D, Divine::kStendarr },
			{ 0x100780, Divine::kTalos },
			{ 0xD987B, Divine::kZenithar },
		};

		// Words that, next to a Divine's name in a spell or effect name, mean the
		// player worships them (Wintersun / Trua style).
		constexpr std::string_view kWorshipWords[] = { "worship", "devot", "follower", "faith", "deity" };

		constexpr float kStandOff = 110.0f;  // how far in front of the shrine to stand
		constexpr auto  kArrivalTimeout = std::chrono::seconds(20);

		struct Placed
		{
			RE::FormID   ref = 0;
			RE::FormID   cell = 0;   // the cell it's in (for exteriors, the exterior cell)
			RE::FormID   world = 0;  // the worldspace, or 0 for interiors
			RE::NiPoint3 pos;
			float        rotZ = 0.0f;
		};

		struct Shrine
		{
			Placed placed;
			Divine divine;
		};

		std::atomic<bool>                                       g_ready = false;
		std::unordered_map<RE::FormID, Shrine>                  g_shrines;          // by reference
		std::unordered_map<RE::FormID, std::vector<Placed>>     g_persistentByCell;  // interior cell -> persistent refs
		std::unordered_map<RE::FormID, std::vector<Placed>>     g_persistentByWorld; // worldspace -> persistent refs

		std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return out;
		}

		// --- Reading plugin files -----------------------------------------------------

		template <class T>
		T Read(const char* a_data)
		{
			T value;
			std::memcpy(&value, a_data, sizeof(T));
			return value;
		}

		// Turns a plugin-local FormID into the FormID the game uses at runtime.
		RE::FormID Resolve(const RE::TESFile* a_file, std::uint32_t a_local)
		{
			const std::uint32_t index = a_local >> 24;
			const RE::TESFile*  owner = index < a_file->masterCount ? a_file->masterPtrs[index] : a_file;
			if (!owner) {
				return 0;
			}
			return owner->IsLight() ?
			           0xFE000000u | (static_cast<std::uint32_t>(owner->GetSmallFileCompileIndex()) << 12) | (a_local & 0xFFF) :
			           (static_cast<std::uint32_t>(owner->GetCompileIndex()) << 24) | (a_local & 0xFFFFFF);
		}

		class PluginScanner
		{
		public:
			std::unordered_map<RE::FormID, std::optional<Divine>> baseCache;
			std::unordered_map<RE::FormID, Shrine>                shrines;
			std::unordered_map<RE::FormID, Placed>                persistent;

			void Scan(const RE::TESFile* a_file)
			{
				_file = a_file;
				const std::string fileName(a_file->GetFilename());
				std::ifstream     in(std::string(a_file->path) + fileName, std::ios::binary);
				if (!in) {
					in.open("Data/" + fileName, std::ios::binary);
				}
				if (!in) {
					spdlog::warn("Couldn't open {} to look for shrines", fileName);
					return;
				}

				char header[24];
				while (in.read(header, sizeof(header))) {
					const std::string_view type(header, 4);
					const auto             size = Read<std::uint32_t>(header + 4);
					if (type != "GRUP") {
						in.seekg(size, std::ios::cur);  // the TES4 header record
						continue;
					}
					const std::string_view label(header + 8, 4);
					const std::uint32_t    contentSize = size - 24;
					if (label != "CELL" && label != "WRLD") {
						in.seekg(contentSize, std::ios::cur);
						continue;
					}
					std::vector<char> buffer(contentSize);
					if (!in.read(buffer.data(), contentSize)) {
						break;
					}
					Walk(buffer.data(), buffer.data() + contentSize, {});
				}
			}

		private:
			struct Context
			{
				RE::FormID world = 0;
				RE::FormID cell = 0;
				bool       persistent = false;
			};

			void Walk(const char* a_begin, const char* a_end, Context a_context)
			{
				for (const char* p = a_begin; p + 24 <= a_end;) {
					const std::string_view type(p, 4);
					const auto             size = Read<std::uint32_t>(p + 4);
					if (type == "GRUP") {
						Context    inner = a_context;
						const auto label = Read<std::uint32_t>(p + 8);
						switch (Read<std::int32_t>(p + 12)) {
						case 1:  // world children
							inner.world = Resolve(_file, label);
							break;
						case 6:  // cell children
							inner.cell = Resolve(_file, label);
							break;
						case 8:  // persistent children
							inner.persistent = true;
							break;
						case 9:  // temporary children
						case 10:
							inner.persistent = false;
							break;
						default:
							break;
						}
						if (size < 24 || p + size > a_end) {
							return;  // malformed
						}
						Walk(p + 24, p + size, inner);
						p += size;
						continue;
					}
					if (p + 24 + size > a_end) {
						return;
					}
					if (type == "REFR") {
						Record(p, size, a_context);
					}
					p += 24 + size;
				}
			}

			void Record(const char* a_header, std::uint32_t a_size, const Context& a_context)
			{
				const auto flags = Read<std::uint32_t>(a_header + 8);
				const auto ref = Resolve(_file, Read<std::uint32_t>(a_header + 12));
				if (flags & 0x20) {  // deleted
					shrines.erase(ref);
					persistent.erase(ref);
					return;
				}
				if (flags & 0x40000) {
					return;  // compressed; placed objects practically never are
				}

				std::uint32_t base = 0;
				Placed        placed{ ref, a_context.cell, a_context.world };
				bool          havePosition = false;
				std::uint32_t sizeOverride = 0;
				const char*   data = a_header + 24;
				for (const char* p = data; p + 6 <= data + a_size;) {
					const std::string_view type(p, 4);
					std::uint32_t          size = Read<std::uint16_t>(p + 4);
					if (sizeOverride) {
						size = sizeOverride;
						sizeOverride = 0;
					}
					const char* field = p + 6;
					if (field + size > data + a_size) {
						break;
					}
					if (type == "XXXX" && size == 4) {
						sizeOverride = Read<std::uint32_t>(field);
					} else if (type == "NAME" && size == 4) {
						base = Resolve(_file, Read<std::uint32_t>(field));
					} else if (type == "DATA" && size == 24) {
						placed.pos = { Read<float>(field), Read<float>(field + 4), Read<float>(field + 8) };
						placed.rotZ = Read<float>(field + 20);
						havePosition = true;
					}
					p = field + size;
				}
				if (!havePosition) {
					return;
				}
				if (auto divine = Classify(base)) {
					shrines[ref] = { placed, *divine };
				} else if (a_context.persistent) {
					persistent[ref] = placed;
				}
			}

			std::optional<Divine> Classify(RE::FormID a_base)
			{
				if (auto it = baseCache.find(a_base); it != baseCache.end()) {
					return it->second;
				}
				std::optional<Divine> result;
				auto                  form = RE::TESForm::LookupByID(a_base);
				if (form && form->Is(RE::FormType::Activator)) {
					auto dataHandler = RE::TESDataHandler::GetSingleton();
					for (const auto& [id, divine] : kVanillaShrines) {
						if (dataHandler->LookupFormID(id, "Skyrim.esm") == a_base) {
							result = divine;
						}
					}
					if (!result) {
						const auto name = Lower(form->GetName());
						if (name.find("shrine") != std::string::npos) {
							for (std::size_t i = 0; i < kNames.size(); ++i) {
								if (name.find(Lower(kNames[i])) != std::string::npos) {
									result = static_cast<Divine>(i);
								}
							}
						}
					}
				}
				baseCache.emplace(a_base, result);
				return result;
			}

			const RE::TESFile* _file = nullptr;
		};

		// --- Finding the city a shrine is in -------------------------------------------

		bool IsInCity(const Shrine& a_shrine, RE::FormID a_city)
		{
			RE::BGSLocation* location = nullptr;
			if (auto cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(a_shrine.placed.cell)) {
				location = cell->GetLocation();
			}
			if (!location && a_shrine.placed.world) {
				if (auto world = RE::TESForm::LookupByID<RE::TESWorldSpace>(a_shrine.placed.world)) {
					location = world->location;
				}
			}
			for (int depth = 0; location && depth < 16; ++depth, location = location->parentLoc) {
				if (location->GetFormID() == a_city) {
					return true;
				}
			}
			return false;
		}

		// --- Getting there ------------------------------------------------------------

		void StandBefore(RE::TESObjectREFR* a_shrine)
		{
			auto        player = RE::PlayerCharacter::GetSingleton();
			const float heading = a_shrine->GetAngleZ();
			auto        position = a_shrine->GetPosition();
			position.x += std::sin(heading) * kStandOff;
			position.y += std::cos(heading) * kStandOff;
			player->MoveTo(a_shrine);
			player->SetPosition(position, true);
			player->SetAngle({ 0.0f, 0.0f, heading + std::numbers::pi_v<float> });  // facing the shrine
		}

		// Once the shrine's area has loaded, step in front of it.
		void WaitForArrival(RE::FormID a_shrine)
		{
			std::thread([a_shrine]() {
				const auto deadline = std::chrono::steady_clock::now() + kArrivalTimeout;
				auto       arrived = std::make_shared<std::atomic<bool>>(false);
				while (!*arrived && std::chrono::steady_clock::now() < deadline) {
					std::this_thread::sleep_for(std::chrono::milliseconds(250));
					SKSE::GetTaskInterface()->AddTask([a_shrine, arrived]() {
						if (*arrived) {
							return;
						}
						auto shrine = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_shrine);
						if (shrine && shrine->GetParentCell() && shrine->Is3DLoaded()) {
							*arrived = true;
							StandBefore(shrine);
						}
					});
				}
				if (!*arrived) {
					spdlog::warn("Shrine {:08X} didn't load in time; left at the arrival point", a_shrine);
				}
			}).detach();
		}

		// Where something is on the open-world map: a worldspace and a position.
		// Things indoors are placed at their location's map marker (e.g. a
		// temple's front door marker), found by walking up the location tree.
		struct WorldPoint
		{
			RE::FormID   world;
			RE::NiPoint3 pos;
		};

		std::optional<WorldPoint> MarkerOf(RE::BGSLocation* a_location)
		{
			for (int depth = 0; a_location && depth < 16; ++depth, a_location = a_location->parentLoc) {
				if (auto marker = a_location->worldLocMarker.get(); marker && marker->GetWorldspace()) {
					return WorldPoint{ marker->GetWorldspace()->GetFormID(), marker->GetPosition() };
				}
			}
			return std::nullopt;
		}

		std::optional<WorldPoint> WorldPointOf(const Shrine& a_shrine)
		{
			if (a_shrine.placed.world) {
				return WorldPoint{ a_shrine.placed.world, a_shrine.placed.pos };
			}
			auto cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(a_shrine.placed.cell);
			return cell ? MarkerOf(cell->GetLocation()) : std::nullopt;
		}

		std::optional<WorldPoint> PlayerWorldPoint()
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			auto cell = player->GetParentCell();
			if (cell && !cell->IsInteriorCell() && player->GetWorldspace()) {
				return WorldPoint{ player->GetWorldspace()->GetFormID(), player->GetPosition() };
			}
			return MarkerOf(player->GetCurrentLocation());
		}

		// A persistent object (always in memory) close to the shrine: something in
		// the same interior cell, or in the same worldspace for an exterior shrine.
		RE::TESObjectREFR* Anchor(const Shrine& a_shrine)
		{
			const auto& placed = a_shrine.placed;
			const auto* candidates = placed.world ? &g_persistentByWorld : &g_persistentByCell;
			const auto  it = candidates->find(placed.world ? placed.world : placed.cell);
			if (it == candidates->end()) {
				return nullptr;
			}
			RE::TESObjectREFR* best = nullptr;
			float              bestDistance = std::numeric_limits<float>::max();
			for (const auto& other : it->second) {
				const float distance = other.pos.GetDistance(placed.pos);
				if (distance < bestDistance) {
					if (auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(other.ref)) {
						best = ref;
						bestDistance = distance;
					}
				}
			}
			return best;
		}
	}

	namespace
	{
		bool GoTo(const Shrine& a_target)
		{
			if (auto shrine = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_target.placed.ref); shrine && shrine->GetParentCell() && shrine->Is3DLoaded()) {
				StandBefore(shrine);
			} else if (auto anchor = Anchor(a_target)) {
				RE::PlayerCharacter::GetSingleton()->MoveTo(anchor);
				WaitForArrival(a_target.placed.ref);
			} else {
				spdlog::info("No way to reach shrine {:08X}", a_target.placed.ref);
				return false;
			}
			spdlog::info("Teleporting to the shrine of {} ({:08X})", Name(a_target.divine), a_target.placed.ref);
			return true;
		}
	}

	std::string_view Name(Divine a_divine)
	{
		return kNames[static_cast<std::size_t>(a_divine)];
	}

	void StartScan()
	{
		std::thread([]() {
			const auto   start = std::chrono::steady_clock::now();
			PluginScanner scanner;
			auto          dataHandler = RE::TESDataHandler::GetSingleton();
			for (const auto* list : { &dataHandler->compiledFileCollection.files, &dataHandler->compiledFileCollection.smallFiles }) {
				for (const auto* file : *list) {
					if (file) {
						scanner.Scan(file);
					}
				}
			}
			for (auto& [ref, placed] : scanner.persistent) {
				if (placed.world) {
					g_persistentByWorld[placed.world].push_back(placed);
				} else {
					g_persistentByCell[placed.cell].push_back(placed);
				}
			}
			g_shrines = std::move(scanner.shrines);
			g_ready = true;
			spdlog::info("Found {} shrines of the Divines in {:.1f}s", g_shrines.size(),
				std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count());
		}).detach();
	}

	std::optional<Divine> TeleportToShrine(RE::FormID a_cityLocation, std::optional<Divine> a_preferred)
	{
		if (!g_ready) {
			spdlog::info("Shrine list isn't ready yet");
			return std::nullopt;
		}
		std::vector<const Shrine*> inCity;
		for (const auto& [ref, shrine] : g_shrines) {
			if (IsInCity(shrine, a_cityLocation)) {
				inCity.push_back(&shrine);
			}
		}
		if (inCity.empty()) {
			spdlog::info("No shrines found in city {:08X}", a_cityLocation);
			return std::nullopt;
		}

		std::vector<const Shrine*> choices;
		if (a_preferred) {
			for (const auto* shrine : inCity) {
				if (shrine->divine == *a_preferred) {
					choices.push_back(shrine);
				}
			}
		}
		if (choices.empty()) {
			choices = inCity;  // no shrine of the worshipped Divine here: any Divine
		}
		static std::mt19937 rng{ std::random_device{}() };
		const Shrine*       target = choices[std::uniform_int_distribution<std::size_t>(0, choices.size() - 1)(rng)];

		return GoTo(*target) ? std::optional(target->divine) : std::nullopt;
	}

	std::optional<Divine> TeleportToNearestShrine(std::optional<Divine> a_divine)
	{
		if (!g_ready) {
			spdlog::info("Shrine list isn't ready yet");
			return std::nullopt;
		}
		const auto here = PlayerWorldPoint();
		if (!here) {
			spdlog::info("Can't tell where the player is on the map");
			return std::nullopt;
		}
		const Shrine* nearest = nullptr;
		float         nearestDistance = std::numeric_limits<float>::max();
		for (const auto& [ref, shrine] : g_shrines) {
			if (a_divine && shrine.divine != *a_divine) {
				continue;
			}
			const auto there = WorldPointOf(shrine);
			if (!there || there->world != here->world) {
				continue;  // only shrines in the same world (Skyrim, Solstheim, ...)
			}
			if (const float distance = there->pos.GetDistance(here->pos); distance < nearestDistance) {
				nearest = &shrine;
				nearestDistance = distance;
			}
		}
		if (!nearest) {
			spdlog::info("No shrine{} found in this world", a_divine ? std::format(" of {}", Name(*a_divine)) : "");
			return std::nullopt;
		}
		return GoTo(*nearest) ? std::optional(nearest->divine) : std::nullopt;
	}

	std::optional<Divine> WorshippedDivine()
	{
		auto player = RE::PlayerCharacter::GetSingleton();
		std::vector<std::string> names;
		if (auto effects = player->AsMagicTarget()->GetActiveEffectList()) {
			for (auto* effect : *effects) {
				if (effect && effect->spell) {
					names.emplace_back(effect->spell->GetName());
				}
				if (effect && effect->GetBaseObject()) {
					names.emplace_back(effect->GetBaseObject()->GetName());
				}
			}
		}
		for (auto* spell : player->GetActorRuntimeData().addedSpells) {
			if (spell) {
				names.emplace_back(spell->GetName());
			}
		}

		for (const auto& name : names) {
			const auto lower = Lower(name);
			for (std::size_t i = 0; i < kNames.size(); ++i) {
				if (lower.find(Lower(kNames[i])) == std::string::npos) {
					continue;
				}
				spdlog::info("Effect or spell naming {}: '{}'", kNames[i], name);
				for (const auto word : kWorshipWords) {
					if (lower.find(word) != std::string::npos) {
						return static_cast<Divine>(i);
					}
				}
			}
		}
		return std::nullopt;
	}
}
