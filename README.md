# Divine Intervention

An SKSE plugin for Skyrim SE/AE, inspired by Morrowind. It adds a **Divine Intervention** spell and scroll that teleport you to the city of the hold you're in.

## What it adds

- **Spell Tome: Divine Intervention:** teaches the spell. It's an Alteration spell at Apprentice level, costs 90 Magicka, and the Apprentice Alteration perk halves the cost. 250 gold.
- **Looks like Oakflesh:** casting it shows Oakflesh's hand glow, sounds and hit effect.
- **Scroll of Divine Intervention:** a single use of the same effect. 80 gold.

## Where it takes you

Choose the mode in the MCM under **Divine Intervention**:

- **A shrine in the hold capital** (the default): you're carried to a Shrine of a Divine in the capital of the hold you're in.
  - If you worship a Divine through Wintersun or Trua and that city has their shrine, you go there. Otherwise it's a random Divine's shrine in that city.
  - If the city has no shrine at all, you arrive at its gates, where fast travel would put you.
- **The nearest shrine:** you're carried to the closest Shrine of any Divine in the world you're in (Skyrim or Solstheim).

**Faith add-ons:** if an add-on tells the mod which Divine you worship, the spell always takes you to the nearest shrine of that Divine, whatever the MCM says. An add-on does this by setting the `DI_WorshippedDivine` global (`DivineIntervention.esp|805`): 0 = none, 1 = Akatosh, 2 = Arkay, 3 = Dibella, 4 = Julianos, 5 = Kynareth, 6 = Mara, 7 = Stendarr, 8 = Talos, 9 = Zenithar.

Without an add-on, the mod guesses your Divine from your active effects and spells: a name containing a Divine's name and a word such as "worship", "devotee" or "follower". The log lists every effect it sees that names a Divine, so the guess can be tuned.

**How it finds the shrines:** at startup, the mod reads your plugin files in the background and notes every placed Shrine of a Divine, including ones added or moved by mods. Shrines in areas that aren't loaded aren't in memory yet. In that case you're first taken to a door or other permanent object in that building or city, then placed in front of the shrine once it has loaded.

It works indoors too. The game knows which hold a dungeon is in, so casting it inside one works the same as outdoors.

In places outside any hold, such as Blackreach, Sovngarde, the Soul Cairn or Apocrypha, nothing happens in the hold-capital mode. You get a message, and a scroll isn't used up.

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

Install the build zip with your mod manager and enable `DivineIntervention.esp`. The MCM needs SkyUI and MCM Helper. It's a light (ESL) plugin, so it doesn't use a load-order slot.

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/DivineIntervention.log`

## Building

`.github/workflows/build.yml` builds the DLL on GitHub Actions. `tools/EspGen` regenerates the `.esp` with Mutagen: `dotnet run --project tools/EspGen -- data/DivineIntervention.esp`.
