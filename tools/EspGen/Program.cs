// Writes DivineIntervention.esp. Usage: dotnet run -- <output.esp>
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

var skyrim = ModKey.FromFileName("Skyrim.esm");
FormKey Vanilla(uint id) => new(skyrim, id);

var mod = new SkyrimMod(ModKey.FromFileName("DivineIntervention.esp"), SkyrimRelease.SkyrimSE);
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;
mod.ModHeader.Author = "bapryor";

const string Description = "Teleports you to the city of the hold you are in.";

// The teleport itself is done by the DLL when the spell or scroll is cast.
var effect = mod.MagicEffects.AddNew("DI_DivineInterventionEffect");
effect.Name = "Divine Intervention";
effect.Description = Description;
effect.Archetype = new MagicEffectArchetype(MagicEffectArchetype.TypeEnum.Script);
effect.CastType = CastType.FireAndForget;
effect.TargetType = TargetType.Self;
effect.Flags = MagicEffect.Flag.NoMagnitude | MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoArea | MagicEffect.Flag.Recover;
effect.MagicSkill = ActorValue.Alteration;
effect.ResistValue = ActorValue.None;
effect.SecondActorValue = ActorValue.None;
effect.MinimumSkillLevel = 25;
effect.BaseCost = 90;
effect.SkillUsageMultiplier = 1;
effect.CastingSoundLevel = SoundLevel.Normal;

Effect MakeEffect() => new() { BaseEffect = effect.ToNullableLink(), Data = new EffectData() };

var spell = mod.Spells.AddNew("DI_DivineIntervention");
spell.Name = "Divine Intervention";
spell.Description = Description;
spell.Type = SpellType.Spell;
spell.CastType = CastType.FireAndForget;
spell.TargetType = TargetType.Self;
spell.EquipmentType.SetTo(Vanilla(0x13F44));  // EitherHand
spell.HalfCostPerk.SetTo(Vanilla(0xC44B7));   // AlterationApprentice25
spell.Flags = SpellDataFlag.ManualCostCalc;
spell.BaseCost = 90;
spell.ChargeTime = 0.5f;
spell.Effects.Add(MakeEffect());

var scroll = mod.Scrolls.AddNew("DI_ScrollDivineIntervention");
scroll.Name = "Scroll of Divine Intervention";
scroll.Description = Description;
scroll.ObjectBounds = new ObjectBounds { First = new(-6, -6, 0), Second = new(6, 6, 2) };
scroll.Model = new Model { File = @"Clutter\Common\Scroll05.nif" };  // the DLL swaps in a vanilla scroll's model
scroll.Type = SpellType.Spell;
scroll.CastType = CastType.FireAndForget;
scroll.TargetType = TargetType.Self;
scroll.EquipmentType.SetTo(Vanilla(0x13F44));
scroll.Flags = SpellDataFlag.ManualCostCalc;
scroll.BaseCost = 90;
scroll.Value = 80;
scroll.Weight = 0.5f;
scroll.Keywords = new() { Vanilla(0xA0E57).ToLink<IKeywordGetter>() };  // VendorItemScroll
scroll.Effects.Add(MakeEffect());

var tome = mod.Books.AddNew("DI_SpellTomeDivineIntervention");
tome.Name = "Spell Tome: Divine Intervention";
tome.ObjectBounds = new ObjectBounds { First = new(-8, -11, -2), Second = new(8, 11, 2) };
tome.Model = new Model { File = @"Clutter\Books\SpellTomeAlteration.nif" };  // the DLL swaps in a vanilla tome's model
tome.BookText = "<p align=\"center\">Divine Intervention</p><p>Pray, and be carried to the walls of the nearest city of the hold where you stand, as the faithful of Morrowind once were carried to the shrines of the Imperial Cult.</p>";
tome.Teaches = new BookSpell { Spell = spell.ToLink() };
tome.Value = 250;
tome.Weight = 1;
tome.Keywords = new() { Vanilla(0x937A5).ToLink<IKeywordGetter>() };  // VendorItemSpellTome
tome.Description = "";

// Settings (FormIDs 0x804/0x805; the DLL looks them up).
var mode = new GlobalShort(mod.GetNextFormKey(), SkyrimRelease.SkyrimSE) { EditorID = "DI_TeleportMode", Data = 0 };  // 0 = hold capital, 1 = nearest shrine
mod.Globals.Add(mode);
var worship = new GlobalShort(mod.GetNextFormKey(), SkyrimRelease.SkyrimSE) { EditorID = "DI_WorshippedDivine", Data = 0 };  // for faith add-ons
mod.Globals.Add(worship);

// The quest MCM Helper needs: an empty DI_MCM script (extends MCM_ConfigBase)
// and a player alias with SkyUI's SKI_PlayerLoadGameAlias.
var quest = mod.Quests.AddNew("DI_MCMQuest");
quest.Name = "Divine Intervention MCM";
quest.Flags = Quest.Flag.StartGameEnabled;
quest.Aliases.Add(new QuestAlias
{
    ID = 0,
    Type = QuestAlias.TypeEnum.Reference,
    Name = "PlayerAlias",
    ForcedReference = new FormLinkNullable<IPlacedGetter>(new FormKey(skyrim, 0x14)),
});
quest.VirtualMachineAdapter = new QuestAdapter
{
    Version = 5,
    ObjectFormat = 2,
    Scripts = { new ScriptEntry { Name = "DI_MCM" } },
    Aliases =
    {
        new QuestFragmentAlias
        {
            Version = 5,
            ObjectFormat = 2,
            Property = new ScriptObjectProperty { Object = quest.ToLink<ISkyrimMajorRecordGetter>(), Alias = 0 },
            Scripts = { new ScriptEntry { Name = "SKI_PlayerLoadGameAlias" } },
        },
    },
};

mod.WriteToBinary(args[0], new Mutagen.Bethesda.Plugins.Binary.Parameters.BinaryWriteParameters
{
    MastersListContent = Mutagen.Bethesda.Plugins.Binary.Parameters.MastersListContentOption.Iterate,
});
Console.WriteLine($"Wrote {args[0]}: effect {effect.FormKey}, spell {spell.FormKey}, scroll {scroll.FormKey}, tome {tome.FormKey}, mode {mode.FormKey}, worship {worship.FormKey}, quest {quest.FormKey}");
