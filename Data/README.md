# Gridfall game data

Everything about units, buildings and cards lives in these CSV files.
Open them in Excel, Google Sheets or any text editor. The game reads them
every time you press **Play**, so you don't need to compile or restart
Unreal after changing a number. Save the file and press Play again.

If something in a file is wrong (a typo in an ability name, a letter where a
number should be), the problem shows in orange text at the top left of the
screen when the match starts.

Things are linked **by name**: a building's `Unit` column names a row in
Units.csv, a card's `Building` column names a row in Buildings.csv, and
Decks.csv names cards. If you rename something, rename it everywhere.

Distances are in Unreal units (100 = 1 meter). A Trooper is about 140 tall,
and the map is 32,000 long (top to bottom) and 21,000 wide, with three lanes.

## Units.csv

| Column | What it does |
|---|---|
| Name | The unit's name. |
| Tier | 1 = in your deck from the start. 2, 3, 4 = its building's card can't be drawn until you unlock that tier in the match (Unlock Tier button, bottom left; costs in Combat.csv Tier2UnlockCost...). 0 = summoned only. |
| Description | What it is and what it does, in your words. |
| Model | Which placeholder model to use: Trooper, Bruiser, Drone, Railgunner, Medic, Buggy, RocketWalker, AssaultTruck, ArtilleryTruck, Tank, RocketCopter, GunnerCopter, Bunker, ShieldDrone or Transporter. Leave blank for a plain box. |
| SquadSize | How many come out together each time the building spawns. |
| Health / Armor / Shield | Defenses. Shield soaks damage first and recharges. Armor blocks up to its value from every hit, and whatever gets past it strips the same amount of armor for good: 9 armor hit for 12 loses 3 health and 3 armor; the next 12-damage hit does 6 and strips 6. Hits no bigger than the armor still do 15% (Combat.csv MinDamageFraction; ArmorStripFactor scales the stripping). |
| Damage | Damage per attack. For healers, the healing per heal. |
| AttackInterval | Seconds between attacks. |
| Range | Attack range, measured edge to edge. Melee is about 100 to 150. |
| AggroRange | How far away it notices enemies. Beyond that it marches toward the enemy Core. |
| MoveSpeed | Units per second. |
| ProjectileSpeed | How fast its shots fly. 0 means the hit lands instantly (melee punches and beams). |
| SplashRadius | Damage radius around the impact. 0 means single target. |
| Accuracy | % chance its projectiles hit **at its maximum range** (grenades too). Closer shots get steadily better, up to 100% point blank (Combat.csv AccuracyAtPointBlank); then the other modifiers in Combat.csv apply (moving/flying targets, weather, uphill/downhill...). Melee and instant beams always hit. |
| Sight | How far it sees through the fog of war. Hills and trees block it; standing on a hill adds to it. Blank = AggroRange + 200. Units only attack enemies their team can see. |
| HoldRange | Optional. If set, the unit keeps walking toward its target while shooting until it's this close, then holds position (the Enforcer uses 300). Blank = it stops as soon as the target is in Range. |
| SquadSpacing | Optional. Gap between members of a squad (centre to centre) when they spawn. Blank = the unit's width + 30. |
| Magazine / Reload | Optional. Magazine = shots before it has to reload (AttackInterval apart); Reload = seconds to reload once it's empty. Blank or 1 = no magazine. |
| Regen | Optional. % of max health it heals every second. |
| Class | Infantry, Vehicle or Drone (others are fine too). Used by BonusAccuracyVs. |
| BonusAccuracyVs | Optional. Extra hit chance against a class, like `Vehicle=50` (Rocket Launcher: 50% more likely to hit vehicles). |
| MissSpread | Optional. How far its misses land from the target, times the normal distance (Artillery Truck: 3). Blank = 1. |
| AimTime | Optional. Seconds it takes to aim at a new target before it can fire (attacks and aimed abilities). Blank = fires straight away. Ranged units start at 1. |
| Evasion | Optional. % chance a projectile that would have hit it misses anyway (the Suicide Drone uses 75). |
| TargetPriority | Optional. `Armored` = goes after enemy units with at least Combat.csv ArmoredThreshold armor first. Blank = nearest enemy. |
| Flying | yes or no. Flying units can only be hit by units with CanHitAir. |
| CanHitAir | yes or no. |
| Healer | yes or no. Healers heal allies instead of attacking. |
| Ability | The unit's signature ability (list below). |
| AbilitySettings | The ability's numbers, written like `Cooldown=8, Damage=35, Radius=220`. Which names an ability uses is in the list below. |
| LevelXP | Total XP needed for each level, like `150, 500, 1000` (three levels). Blank = never levels up. |
| Width / Height | The unit's size. This sets the collision size and the health bar position. |
| Notes | Anything you want to tell Claude, such as a new ability idea. The game ignores this column. |

**XP and levels.** Each player's units earn XP per unit type: 1 XP per point of
damage dealt (shield or health), healing done, or shield restored. When a type
reaches the next LevelXP total, a **Level Up** card for it goes into your hand
(even past 5 cards). Click it to see the upgrades you can pick from
UnitUpgrades.csv. A picked upgrade applies to that type's units on the field and
every squad that spawns afterward.

Abilities and their settings:

| Ability | Settings | Built? |
|---|---|---|
| None | | yes |
| FragGrenade | Cooldown, Damage, Radius (blast), Range (throw), Accuracy (blank = the unit's) | yes |
| Charge | Cooldown, Damage (the slam at the end), Range (how close it must be to start) | yes |
| DiveBomb | Damage, Radius (blast), Range (how close to a building to dive), AnyTarget=1 to dive on units too. The unit dies. | yes |
| PiercingShot | Width (of the line it hits). Uses the unit's Damage and Range. | yes |
| ShieldPulse | Cooldown, Restore (% of max shield), Radius | yes |
| Mark | ArmorLoss, PerBlocked, Cooldown, Duration. Marks an armored enemy in range. | yes |
| CloakedStrike | CritMultiplier. Invisible and untargetable until its first attack. | yes |
| Summon | Unit (a name from Units.csv), Count, Uses (0 = unlimited, uses Cooldown) | yes |
| ArmCannon | Cooldown, Damage, Radius (small blast), ProjectileSpeed, Knockback, Accuracy (blank = the unit's), Shots + ShotDelay (Shots > 1 fires a quick salvo). A heavy shot between normal attacks. | yes |
| Flare | Cooldown, Range (how far ahead it's fired), Radius, Duration (seconds), AccuracyBonus (% added to hit chance for your shots fired from or into the lit area). Removes the fog in the area. | yes |
| LayMines | Cooldown, Damage, Radius (blast), Trigger (how close an enemy must get), Uses (0 = unlimited), Lifetime (seconds, 0 = forever). Dropped while fighting; the enemy can't see them. | yes |
| Burst | Shots, ShotDelay (seconds between shots in a burst), Reload (seconds after the last shot). Replaces AttackInterval. | yes |
| DomeShield | Radius, Capacity (damage soaked before it breaks), Recharge (seconds until it comes back). Enemy projectiles fired from outside into the dome stop at its edge; shots from inside go out. | yes |
| Deploy | SetupTime, DeployRange (how close an enemy must be before it sets up), Barrels (cannons firing together), GrenadeCooldown, GrenadeDamage, GrenadeRadius, GrenadeRange, GrenadeAccuracy (blank = the unit's). Can't move or shoot while setting up; never moves once deployed. | yes |
| Barrier | Cooldown, Armor, Duration. In a fight, gains Armor extra armor for Duration seconds. | yes |
| Jetpack | Cooldown, Duration, FireRate (% faster attacks), Fly (1 = airborne for the duration, 0 = stays on the ground). In a fight, jets up and fires faster for Duration seconds. | yes |
| Transport | Unit (which squad it carries), Squads, UnloadRange (unloads once when an enemy is this close), ShellRadius, ShellReduction (% less damage taken by allies near it). | yes |

## UnitUpgrades.csv

One row per upgrade, so a unit can have as many as you like.

| Column | What it does |
|---|---|
| Unit | Which unit it upgrades (a name from Units.csv). |
| Upgrade | The upgrade's name. |
| Level | The unit level needed before it shows up as a choice. Every Level Up card offers all upgrades you qualify for and don't have yet. |
| SquadMember | 0 or blank = the whole squad. 1, 2, 3... = only that member of the squad. |
| Cost | Energy cost when picked (0 = free). |
| Description | What it does, in your words. |
| StatChanges | Stat changes, written like `Armor+10, AttackInterval*0.8, SplashRadius=150`. Use + to add, - to subtract, * to multiply, = to set. Stats: Health, Armor, Shield, Damage, AttackInterval, Range, AggroRange, MoveSpeed, ProjectileSpeed, SplashRadius, Sight, Accuracy, Evasion, SquadSize (bigger squads from the next spawn on), Magazine, Reload, Regen, AimTime. |
| Ability / AbilitySettings | An ability the upgrade gives, same names as in Units.csv. If the upgrade is for one SquadMember, it replaces that member's ability (the Trio's hound replaces a grenade). Otherwise it's added alongside the unit's other abilities, each with its own cooldown (Wheels can have flare, mines and drone at once). |
| ReplaceAbility | `yes` = a whole-squad upgrade's ability replaces the unit's main one instead of being added (the Enforcer's Rocket Salvo replaces its arm cannon). |
| Notes | For Claude; the game ignores it. |

## Buildings.csv

| Column | What it does |
|---|---|
| Name, Description | The building's name and what it does. |
| Model | Placeholder model: AssemblyBay, ServoWorks, DroneNest, RailForge, RepairSpire or FlakPylon. |
| Unit | Which unit it spawns (a name from Units.csv). Leave blank for a turret. |
| SpawnInterval | Seconds between squads. |
| Health / Armor / Shield | The building's defenses. |
| Width / Height | The building's size. |
| TurretDamage, TurretInterval, TurretRange, TurretProjectileSpeed, TurretSplashRadius | Turrets only. |
| TurretAirOnly | yes means it only shoots flyers. |
| TurretAccuracy | % chance a turret shot hits, before the modifiers in Combat.csv. |
| Sight | How far it sees through the fog of war (at least TurretRange + 200 for turrets). Blank = 1200. |
| HealPerSecond, HealRadius | Repair buildings (Repair Spire): health restored per second to your team's hurt units and buildings within HealRadius. |
| Notes | For Claude; the game ignores it. |

Upgrades add +25% health, damage, spawn speed and repair rate per level. A building with no Unit
is a **defense** (orange card, goes in the support deck): Flak Pylon, Sentry Gun, Repair Spire.

## Cards.csv

A building card's **Tier** comes from the unit its building spawns (turrets are tier 1).
The optional Tier column overrides it. Cards above your unlocked tier stay in your deck
and aren't drawn until you unlock their tier.

| Column | What it does |
|---|---|
| Name | The card's name. |
| Type | Building, Upgrade (permanent boost), Tactic (timed boost), Spell (targeted, see below) or Resource. (Level Up cards are made automatically.) |
| Cost | Energy cost. |
| Building | Building cards: which building it places. A card with a Building filled in is always a Building card, whatever Type says. |
| IncomeBonus | Resource cards: extra energy per second for the rest of the match. |
| InstantEnergy | Resource cards: energy right away. |
| EffectUnit | Upgrades and Tactics: which unit it boosts. Leave blank to boost all your units. |
| EffectDuration | Tactics: how many seconds it lasts. |
| AttackSpeedMultiplier | Upgrades and Tactics: 1.3 means 30% faster attacks. |
| DamageTakenMultiplier | Upgrades and Tactics: 0.7 means 30% less damage taken. |
| ShieldPercent | Tactics: every unit on your team (you and your ally) gets this % of its max health as extra shield, gone after EffectDuration seconds (Shield Surge: 20). |
| OneUse | `yes` = the card leaves your deck once played instead of going to the discard pile (Capacitor Burst). |
| Description | The text shown on the card. |
| SpellEffect | Targeted spells: Damage, EMP, Smoke, Heal or Slow. Click the card, then the map (you see the area under the mouse). |
| Radius | Spells: size of the area. |
| Amount | Spells: Damage = damage (per second if it has an EffectDuration); EMP = shield knocked out; Smoke = % more misses for shots at anything inside; Heal = health per second for your team inside; Slow = % slower for enemies inside. |
| Delay | Spells: seconds before it lands (the area shows dim until then). |

Spells use EffectDuration for how long the area lasts (blank = instant, for Damage and EMP).
Bots cast spells when a few enemy units (or their own hurt units, for heals) are inside the area:
Combat.csv `Bot<Easy|Normal|Hard>SpellMinTargets` (4 / 3 / 2).

## Combat.csv

Game-wide combat rules, one per row: Rule, Value, Description. Right now
these are the accuracy rules. A projectile's chance to hit starts at the
unit's Accuracy and is multiplied by each rule that applies (distance,
moving target, flying target, each obstruction, weather, high ground). A
missed shot lands beside the target; splash damage still goes off where it
lands.

It also holds the deck sizes, the health bar mode and these:

- **Bot difficulty** (picked in the deck builder): `BotEasy...`, `BotNormal...`, `BotHard...`
  rows set how often a bot thinks, its income, how often it hesitates, how picky it is with
  spells, how often it sends expeditions and upgrades, and whether it weighs its cards (Hard)
  or picks at random.
- **Accuracy extras**: `TerrainCoverAccuracy` (a hill between shooter and target),
  `Weather...Accuracy` (the fog and acid rain zones, now shown on the minimap).
- **Performance**: `MaxEffects` and `MaxWrecks` cap visual effects and wrecks in huge fights.
- **Balance test** (sandbox): `BalanceBudget` (energy per side; squads = budget / card cost),
  `BalanceSpeed`, `BalanceTimeout`, `BalanceBothSides`.

## Neutrals.csv (camps in the side lanes)

The map has three lanes. The left lane has camps that give **economy**
rewards, the right lane has camps that give **military** rewards, and the
middle lane is for fighting the other team. Buildings and the Core send their
units up the middle lane. The side lanes are reached with **Send Expedition**
(buttons at the bottom left): it costs ExpeditionCost energy (Combat.csv) and
sends one squad of each unit type your buildings make (or the Core's wave if
you have no unit buildings), up to ExpeditionMaxSquads. You can have one
expedition per side lane; once all of it is dead you can send another.

Camps shoot at both teams. The team that lands the last hit gets the camp's
Reward, and the camp comes back after RespawnTime.

| Column | What it does |
|---|---|
| Name / Description | The camp's name and what it is. |
| Lane | Left, Middle or Right. |
| Along | Distance from the map's centre line. 0 = one camp in the middle; more than 0 = one camp on each team's half, that far from the centre. |
| Model | Placeholder building model (same names as Buildings.csv). |
| Health / Armor / Shield / Width / Height | Like buildings. Remember armor stops any hit smaller than it. |
| TurretDamage ... TurretAccuracy | Its turret, same as Buildings.csv. Shoots the closest unit of either team. |
| Reward | A card from Cards.csv whose effect the whole team gets: Resource cards give energy and income, Tactic cards a timed boost, Upgrade cards a permanent boost (stacks). Reward cards don't need to be in a deck. |
| RespawnTime | Seconds until it comes back. 0 = never. |

## Core.csv

The Core sends a wave of units up the middle lane on a timer. Each row is a
Core level; the Upgrade Core button (bottom left) buys the next one.

| Column | What it does |
|---|---|
| Level | 1, 2, 3... in order. Level 1 is what the Core starts at. |
| Cost | Energy to upgrade to this level (level 1's is ignored). |
| SpawnInterval | Seconds between waves. |
| Units | One squad of each per wave, like `The Trio, Enforcer, Enforcer`. Names from Units.csv; repeat a name for more squads. |
| Description | Short text shown on the Upgrade Core button. |

## Models.csv (3D models)

One row per unit, building or `Core` that should use a real model instead of the
code-built placeholder. Rows with no Mesh, or units with no row, keep the placeholder.
Asset paths are from the project's Content folder, with or without `/Game/` in front
(e.g. `Gridfall/Models/Enforcer/Enforcer`). A path that doesn't exist shows on screen.

| Column | Meaning |
|---|---|
| Name | A unit or building name, or `Core`. |
| Mesh | The model. Rigged (animated) or plain. |
| Idle / Walk / Attack / Death | Animations. Attack plays when it fires (rapid fire doesn't restart it every shot). |
| Ability | Optional animation for the signature ability shot (the Enforcer's Arm Cannon). Blank = uses Attack. |
| Height | The model is resized to this height and its feet put on the ground. Blank = the Height from Units.csv/Buildings.csv. 0 = keep the model's own size. |
| Scale | Extra size multiplier after Height. Usually 1. |
| Yaw | Turns the model so it faces the way it walks. Try -90, 90, 0 or 180. |
| OffsetZ | Moves it up (positive) or down. |
| WalkAnimSpeed | How fast the walk animation's feet move, in units per second, so feet don't slide. Blank = normal speed. |
| TeamRing | yes/no: glowing team-colored ring on the ground. |
| TeamMaterials | Words that pick out the model's neon materials, comma-separated (e.g. `TeamGlow`). Those parts glow in the owner's team color (cyan, red...). Blank = any material named with Glow, Neon, Team or Emissive. |
| GlowStrength | How bright that neon glows. Default 3. |

New FBX models go in the repo's `Models` folder (see `Models/README.md`); Update.bat imports them.
A filled-in row in Project Settings > Game > Gridfall Visuals still wins over this file.

## Effects.csv (explosions, muzzle flashes, hits, lasers)

Realistic effects from the free Fab packs (Niagara systems). A row whose asset is
missing on this PC, or a blank row, falls back to the game's built-in effect.

| Column | Meaning |
|---|---|
| Name | Which effect: Explosion Small / Medium / Large, Muzzle Flash, Impact, Beam. |
| Asset | The Niagara system, a path from Content (e.g. `NiagaraExamples/FX_Explosions/NS_Explosion`). |
| Scale | Size multiplier. |
| Radius | Explosions: the blast radius this effect looks right at. It's resized to match each blast. |
| Brightness | Multiplies the team color handed to the effect. |
| ColorParam | The effect's own color setting that gets the team color (the laser pack's is `Color`). Blank = keep its colors. |
| ScaleParam | The effect's own size setting, if it has one (the laser pack's is `Scale`). Blank = resize the whole effect. |
| Lifetime | Seconds until the effect is removed (it stops making new smoke/sparks at 60% of this). Default 1.5. |

Meshy texture effects (PNG sources in `Art/FractureBasin/VFX`, imported by Update.bat). Their
Asset is a texture under `Gridfall/Art/...`, and they win over the Niagara ones:

- **Pulse Bolt**: the blaster bolt, a team-tinted core/halo mask.
- **Pulse Muzzle**: the muzzle flash.
- **Explosion Flipbook**: the 48-frame explosion (8x8 sheet, 24 fps). Delete the row to go back to Niagara.

## Environment.csv (terrain, trees, rocks, plants)

Dresses the map. Gameplay shapes (lanes, mesas, bases, where trees stand) stay in code;
this only says what they look like. Missing packs fall back to plain colors/shapes.

The ground is one sculpted terrain: flat lanes and bases, low dunes between the lanes,
flat-topped mesas (the hills), and mountains around the edge. It's painted with four layers.

| Kind | What it is | Scale | Count |
|---|---|---|---|
| TerrainSand | Texture (+ Normal) for open ground | Size of one texture tile | - |
| TerrainLane | Texture for the three lanes | Tile size | - |
| TerrainRock | Texture for steep slopes (mesa sides, mountains) | Tile size | - |
| TerrainBase | Texture for the base floors | Tile size | - |
| Pad | Texture for the raised build pads | Tile size | - |
| Tree | Models for the groves (several rows = mixed) | Size multiplier | - |
| BorderTree | Trees on the ridges outside the map | Size multiplier | How many |
| Rock | Big rocks on mesa rims and in the rough | Size multiplier | How many |
| MountainRock | Boulders on the mountains outside the map | Size multiplier | How many |
| LaneStone | Stones and pebbles along lane edges | Size multiplier | How many |
| Grass, Plant, Flower | Ground cover off the lanes (flowers in patches) | Size multiplier | How many |
| TerrainRoad | Texture for the old asphalt road painted down each lane (Combat.csv RoadWidth sets its width) | Tile size | - |
| TerrainShoulder | Texture for gravel shoulders beside the road and along lane edges | Tile size | - |
| DecalCrack | Crack decals on the road | Decal size | How many |
| DecalPaint | Faded centre-line dashes down each road | Dash size | - |
| DecalDust | Dust drifts on shoulders and lanes | Decal size | How many |
| LaneRoad | Broken road meshes (switched off; the painted road replaced them) | - | - |
| LaneShrub | Shrubs and small rocks inside the lanes, off the road | Size multiplier | How many |
| TerrainMud | Texture (+ Normal) for mud patches and the river bed (optional; plain dark mud otherwise) | Tile size | - |
| Water | A water material for the river (optional; plain dark water otherwise) | - | - |

Height (optional, for the scattered kinds): how tall each model is, in game units (a unit is
about 150). Packs use different scales, so this is easier than guessing a Scale. Blank = use Scale.
Grass is the taller shrubs (yucca, creosote); Plant is low scrub and succulents.

Textures from `Art/` (e.g. Meshy's Fracture Basin pack) are imported to `Gridfall/Art/...` by
Update.bat; drop new PNGs in a subfolder of `Art/` and bump `Tools/AssetsVersion.txt`.

Tint (optional): three numbers "R G B" that recolor a texture, e.g. `1.2 1 0.8` for warmer.
Lower Grass/Plant counts make the game run faster on slower PCs.

## River and mud

A river crosses the middle of the map east to west (it crosses each lane at the centre line, so
it's fair to both teams), and there are mud patches, mostly on the river banks. Ground units
wade slower through both: RiverMoveSpeed and MudMoveSpeed in Combat.csv. Flyers aren't slowed.

## Fog of war and terrain

- Every unit, building and Core sees out to its Sight. Anything outside your
  team's sight is hidden, and the ground is darkened: lighter where you've
  been before, darker where you never have. Cores are always known, and an
  enemy building stays shown once you've spotted it.
- Units only pick fights with enemies their team can see. With nothing in
  sight they march on the enemy Core.
- Hills block sight, and standing on one sees further (HighGroundSightPer100
  in Combat.csv). Shooting down from a hill is more accurate (DownhillAccuracyPer100) and shooting up at one is less accurate (UphillAccuracyPer100).
- Trees block ground units' sight (you can see into the edge of a grove but
  not through it). Shots with no splash can hit a tree in the way instead
  (TreeBlockChance). Explosions on the ground destroy trees for good.
- CoreSight in Combat.csv sets how far a Core sees.

## Decks.csv

Each row puts copies of a card into a starter deck. Deck is `Unit` or
`Resource`, matching the two decks you alternate drawing from. If the
Resource deck is empty (as now), every draw comes from the Unit deck and
energy comes only from StartingEnergy and EnergyIncome in Combat.csv.

The Unit rows are the **starter deck**: bots play it, and the deck builder's
**Starter deck** button loads it. It must hold exactly `DeckSize` cards (Combat.csv, 20).

## Pregame deck builder

Every match opens on the deck builder; nothing moves until every human presses Play.
You build **two decks**, drawn from in turn during the match:

- **Unit deck** (left panel): buildings that spawn units. Exactly `DeckSize` cards (20).
- **Support deck** (right panel): defenses, spells, upgrades and economy cards.
  Exactly `SupportDeckSize` cards (12).
- Middle: every card you can put in a deck (neutral camp rewards aren't offered). Tabs filter
  by tier. Building cards show what they spawn, how often, and the unit's HP, armor, damage and
  range. Click a card to add a copy to the deck it belongs in; click a deck row to take one out.
- At most `MaxCopies` (3) of a card, and the unit deck needs at least one Tier 1 building.
  **Play** unlocks when both decks follow the rules. **Play in Sandbox** goes straight into the sandbox.
- Tier 2-4 cards stay in your deck undrawn until you unlock their tier in the match.
- Cards are color coded by what they do, in the deck builder and in your hand: **Unit** blue
  (building that spawns units), **Defense** orange (turret building), **Spell** purple (tactic,
  timed effect), **Upgrade** green, **Economy** gold (energy or income), **Level Up** pink.
- Your last decks are remembered in `Saved/Gridfall/Deck.csv` (not in Data, so it isn't pushed).
  If cards changed and they no longer follow the rules, you get the starter decks instead.
- Combat.csv `SkipDeckBuilder` 1 skips the screen and plays the starter decks.

In the match the two draw piles sit either side of your hand (unit deck left, support deck
right); the one with a white frame draws next.

## Checking the CSVs

Update.bat runs `Tools/CheckData.py` before compiling. It lists broken rows: names that point
at nothing, numbers that aren't numbers, starter decks of the wrong size, cards in the wrong
deck, and building cards whose Type got changed (the Excel fill-down mistake). It never stops
the update; press a key to carry on.

## Tips

- To try an idea without losing the original, copy a row, give it a new
  name, and point a building or card at it.
- Rows that start with `#` are ignored, which is handy for parking ideas.
- If you describe something the game can't do yet (a new ability, a new
  kind of card), write it in Notes and tell Claude.

## Sandbox (testing units)

Click **Sandbox** at the top right during a match. Bots, Core waves and building spawns
pause, every unit is cleared, the fog of war is lifted, and the camera jumps to the middle
lane. On the right:

- Pick **your unit** and the **enemy unit** with < and >, and how many squads with - and +.
- **Spawn both sides** (or one side). They start a little apart, walk up to each other and
  fight exactly as in a match. Spawn more at any time. **Clear all units** wipes the field.
- **Stats** panel (left of it): change the selected unit's Health, Armor, Shield, Damage,
  Attack Interval, Range, Aggro Range, Move Speed, Accuracy, Splash, Evasion, Sight, Stop Range
  (HoldRange), Squad Spacing, Aim Time, Magazine, Reload, Regen and Card Cost (the building card that
  spawns it; saved to Cards.csv) with - and +, followed (indented) by every number its
  ability uses: cooldown, damage, blast radius, range, accuracy and so on, then the numbers of
  every ability its upgrades give (e.g. "Jetpack: Fire Rate %"). Numbers the spreadsheet leaves
  blank show the value the game uses by default. **Click a number to type an exact value**
  (Enter to set it, Escape to cancel). Save also writes upgrade abilities to UnitUpgrades.csv.
- **Click any unit** (in the sandbox or a match) to see its portrait and stats at the bottom. Units already fighting change instantly.
  Click the title to switch between your unit and the enemy unit.
- Changes last until you stop playing. **Save these stats to Units.csv** writes them into the
  spreadsheet (close it in Excel first). Then push it with GitHub Desktop as usual.

Combat.csv `SandboxCenterY` (default 4500) and `SandboxGap` (2400) set where the two sides spawn.
Click **Exit Sandbox** to carry on with the match.

### Upgrades in the sandbox

Under the sandbox panel are **Your upgrades** and **Enemy upgrades**: every upgrade the selected
unit has, as toggles. Ticked upgrades are on for the units you spawn from then on (spawn again
to see a change). Changing the unit clears its ticks. Cards, buildings and the action buttons
are hidden in the sandbox.

### Unit ideas

**Unit ideas...** (under Clear all units) opens a window: pick a unit (or General) with < and >,
type the idea in your own words and click **Save idea**. Each idea becomes a row in
`Data/Ideas.csv` (Date, Unit, Idea, Status = New). Push it with GitHub Desktop like the other
CSVs. Claude reads it before every update, builds what it can and marks those rows `Done`.

### Card ideas

`Data/CardIdeas.csv` is a planning sheet, not game data: the game never reads it. It holds
Cyborg playstyle and faction-resource ideas, several options for every open card slot in the
40-card launch set, upgrade ideas for units that have none, and combo ideas. Mark the ones you
want in the **KylePick** column and push; Claude turns picks into real rows in the other CSVs.

## Sounds.csv (sound effects)

One row per event: Event, Sound, Volume, PitchVariance, MaxPerSecond.

- **Sound** is a WAV name from the repo's `Sounds/` folder (imported by Update.bat into
  /Game/Gridfall/Sounds), or a full asset path such as `/Game/MyPack/S_Boom.S_Boom` for a
  Fab sound pack.
- **Volume** 0-1 (times the player's Volume setting). **PitchVariance** 0.08 = each play is
  up to 8% higher or lower, so repeats don't sound robotic. **MaxPerSecond** caps how often
  that event can play.
- Weapon sounds: `Fire:<unit name>` (and `Fire:<unit name>:Ability`) win over the generic
  `FireAbility`, `FireBeam`, `FireTurret`, `FireSplash` and `Fire` rows.
- Spells: `Spell:<Damage|EMP|Smoke|Heal|Slow>`, else `Spell`.
- The WAVs in `Sounds/` are simple placeholders made by `Tools/MakeSounds.py`. To replace one,
  drop a 16-bit WAV with the same name into `Sounds/` and bump `Tools/AssetsVersion.txt`.
- Map sounds fade with distance from the camera's focus (Combat.csv SoundAudibleRadius) and
  are capped overall (MaxSoundsPerSecond).
