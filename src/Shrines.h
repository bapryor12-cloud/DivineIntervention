#pragma once

// Finds the Shrines of the Nine Divines placed in the world and teleports the
// player to one.
//
// Placed objects in areas that aren't loaded aren't in memory, so at startup a
// background thread reads the loaded plugin files and notes every placed shrine
// (where it is and in which cell), plus the permanent ("persistent") objects
// such as doors, which are always in memory and give a way to get there.
namespace Shrines
{
	enum class Divine
	{
		kAkatosh,
		kArkay,
		kDibella,
		kJulianos,
		kKynareth,
		kMara,
		kStendarr,
		kTalos,
		kZenithar,
		kTotal
	};

	std::string_view Name(Divine a_divine);

	// Start reading the plugins in the background (call at kDataLoaded).
	void StartScan();

	// Teleports the player to a shrine in the given city (its location form),
	// preferring the given Divine. Returns the chosen Divine, or nothing if the
	// city has no known shrine (the caller then falls back to the city gates).
	std::optional<Divine> TeleportToShrine(RE::FormID a_cityLocation, std::optional<Divine> a_preferred);

	// Teleports the player to the nearest known shrine (of the given Divine, if
	// any). Returns the chosen Divine, or nothing if no shrine could be found.
	std::optional<Divine> TeleportToNearestShrine(std::optional<Divine> a_divine);

	// The Divine the player worships through Wintersun or Trua, if one can be found.
	std::optional<Divine> WorshippedDivine();
}
