# Divine Intervention

An SKSE plugin for Skyrim SE/AE, inspired by Morrowind. It adds a **Divine Intervention** spell and scroll that teleport you to the city of the hold you're in.

## What it adds

- **Spell Tome: Divine Intervention:** teaches the spell. It's an Alteration spell at Apprentice level, costs 90 Magicka, and the Apprentice Alteration perk halves the cost. 250 gold.
- **Looks like Oakflesh:** casting it shows Oakflesh's hand glow, sounds and hit effect.
- **Scroll of Divine Intervention:** a single use of the same effect. 80 gold.

## Where it takes you

You arrive where fast travel to that city would put you, so for walled cities that's outside the gates.

| Hold | City |
|---|---|
| Whiterun Hold | Whiterun |
| Haafingar | Solitude |
| Eastmarch | Windhelm |
| The Rift | Riften |
| The Reach | Markarth |
| Falkreath Hold | Falkreath |
| The Pale | Dawnstar |
| Hjaalmarch | Morthal |
| Winterhold | Winterhold |
| Solstheim (Dragonborn DLC) | Raven Rock |

It works indoors too, for example inside a dungeon. The game knows which hold a dungeon is in.

In places outside any hold, such as Blackreach, Sovngarde, the Soul Cairn or Apocrypha, nothing happens. You get a message, and a scroll isn't used up.

## Where to buy it

Each of these vendors stocks one tome and two scrolls:
- the court wizards: Farengar, Sybille Stentor, Wuunferth, Wylandriah, Calcelmo, Madena and Falion
- Tolfdir at the College of Winterhold
- Talvas at Tel Mithryn

Vendors you've already visited restock on their normal schedule, so the items can take a couple of in-game days to show up.

## Requirements

- SKSE64 for your game version
- Address Library for SKSE Plugins ("All in one (Anniversary Edition)" for AE)
- Dragonborn DLC is optional. Without it, Solstheim and Talvas are skipped.

## Install

Install the build zip with your mod manager and enable `DivineIntervention.esp`. It's a light (ESL) plugin, so it doesn't use a load-order slot.

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/DivineIntervention.log`

## Building

`.github/workflows/build.yml` builds the DLL on GitHub Actions. `tools/EspGen` regenerates the `.esp` with Mutagen: `dotnet run --project tools/EspGen -- data/DivineIntervention.esp`.
