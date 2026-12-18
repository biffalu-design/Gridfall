# Gridfall game data

Everything about units, buildings and cards lives in these four files.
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
and the map is 20,000 wide.

## Units.csv

| Column | What it does |
|---|---|
| Name | The unit's name. |
| Description | What it is and what it does, in your words. |
| Model | Which placeholder model to use: Trooper, Bruiser, Drone, Railgunner or Medic. Leave blank for a plain box. |
| SquadSize | How many come out together each time the building spawns. |
| Health / Armor / Shield | Defenses. Shield soaks damage first and recharges. Armor reduces every hit by its value, and a hit bigger than the armor blows part of it off. |
| Damage | Damage per attack. For healers, the healing per heal. |
| AttackInterval | Seconds between attacks. |
| Range | Attack range, measured edge to edge. Melee is about 100 to 150. |
| AggroRange | How far away it notices enemies. Beyond that it marches toward the enemy Core. |
| MoveSpeed | Units per second. |
| ProjectileSpeed | How fast its shots fly. 0 means the hit lands instantly (melee punches and beams). |
| SplashRadius | Damage radius around the impact. 0 means single target. |
| Flying | yes or no. Flying units can only be hit by units with CanHitAir. |
| CanHitAir | yes or no. |
| Healer | yes or no. Healers heal allies instead of attacking. |
| Ability | The unit's signature ability: None, FragGrenade, Charge, DiveBomb, PiercingShot or ShieldPulse. |
| AbilityCooldown | Seconds between uses. |
| AbilityDamage / AbilityRadius / AbilityRange | Ability numbers. What they mean depends on the ability (see below). |
| Width / Height | The unit's size. This sets the collision size and the health bar position. |
| Notes | Anything you want to tell Claude, such as a new ability idea. The game ignores this column. |

What the ability numbers mean:

| Ability | AbilityDamage | AbilityRadius | AbilityRange |
|---|---|---|---|
| FragGrenade | grenade damage | blast radius | throwing range |
| Charge | damage of the slam at the end of the charge | (unused) | how close it must be to start charging |
| DiveBomb | explosion damage (the unit dies) | blast radius | how close to a building it must be to dive |
| PiercingShot | (unused, uses Damage) | width of the line it hits | (unused, uses Range) |
| ShieldPulse | % of max shield restored | pulse radius | (unused) |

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
| Notes | For Claude; the game ignores it. |

Upgrades add +25% health, damage and spawn speed per level.

## Cards.csv

| Column | What it does |
|---|---|
| Name | The card's name. |
| Type | Building, Upgrade (permanent boost), Tactic (timed boost) or Resource. |
| Cost | Energy cost. |
| Building | Building cards: which building it places. |
| IncomeBonus | Resource cards: extra energy per second for the rest of the match. |
| InstantEnergy | Resource cards: energy right away. |
| EffectUnit | Upgrades and Tactics: which unit it boosts. Leave blank to boost all your units. |
| EffectDuration | Tactics: how many seconds it lasts. |
| AttackSpeedMultiplier | Upgrades and Tactics: 1.3 means 30% faster attacks. |
| DamageTakenMultiplier | Upgrades and Tactics: 0.7 means 30% less damage taken. |
| Description | The text shown on the card. |

## Decks.csv

Each row puts copies of a card into a starter deck. Deck is `Unit` or
`Resource`, matching the two decks you alternate drawing from.

## Tips

- To try an idea without losing the original, copy a row, give it a new
  name, and point a building or card at it.
- Rows that start with `#` are ignored, which is handy for parking ideas.
- If you describe something the game can't do yet (a new ability, a new
  kind of card), write it in Notes and tell Claude.
