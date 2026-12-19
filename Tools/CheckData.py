"""
Gridfall data checker. Update.bat runs it before compiling (with the Python that
ships with Unreal), and you can run it yourself:

    python Tools/CheckData.py

It reads the CSVs in Data/ and lists anything that looks broken: names that
point at nothing, numbers that aren't numbers, decks of the wrong size, and
the Excel fill-down mistake that once turned every card into a Resource.
The game still starts if there are problems; it just shows them on screen too.

Exit code: 0 = all good, 1 = problems found.
"""

import csv
import os
import sys

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data")
problems = []


def problem(file_name, row_number, text):
    where = f"{file_name} row {row_number}" if row_number else file_name
    problems.append(f"{where}: {text}")


def load(file_name):
    """Rows as dicts, skipping blank rows and rows that start with #. Each row gets _row (the Excel row number)."""
    path = os.path.join(DATA, file_name)
    if not os.path.exists(path):
        return None
    try:
        with open(path, newline="", encoding="utf-8-sig") as handle:
            reader = csv.reader(handle)
            rows = list(reader)
    except UnicodeDecodeError:
        with open(path, newline="", encoding="cp1252") as handle:
            rows = list(csv.reader(handle))
    if not rows:
        problem(file_name, 0, "the file is empty")
        return []
    header = [cell.strip() for cell in rows[0]]
    seen = set()
    for column in header:
        if column and column.lower() in seen:
            problem(file_name, 1, f'the column "{column}" appears twice')
        seen.add(column.lower())
    result = []
    for index, cells in enumerate(rows[1:], start=2):
        if not any(cell.strip() for cell in cells):
            continue
        if cells[0].strip().startswith("#"):
            continue
        if len(cells) > len(header) and any(cell.strip() for cell in cells[len(header):]):
            problem(file_name, index, "has more cells than there are column names (a stray comma?)")
        row = {header[i]: (cells[i].strip() if i < len(cells) else "") for i in range(len(header))}
        row["_row"] = index
        result.append(row)
    return result


def names(rows, column="Name"):
    return {row[column].lower(): row for row in rows if row.get(column)}


def is_number(text):
    try:
        float(text)
        return True
    except ValueError:
        return False


# Columns that must hold numbers (blank is fine: the game uses a default).
NUMERIC = {
    "Units.csv": ["Tier", "SquadSize", "Health", "Armor", "Shield", "Damage", "AttackInterval", "Range", "AggroRange",
                  "MoveSpeed", "ProjectileSpeed", "SplashRadius", "Accuracy", "Sight", "HoldRange", "SquadSpacing",
                  "AimTime", "Magazine", "Reload", "Regen", "Evasion", "MissSpread", "Width", "Height"],
    "Buildings.csv": ["SpawnInterval", "Health", "Armor", "Shield", "Width", "Height", "TurretDamage", "TurretInterval",
                      "TurretRange", "TurretProjectileSpeed", "TurretSplashRadius", "TurretAccuracy", "Sight"],
    "Cards.csv": ["Cost", "IncomeBonus", "InstantEnergy", "EffectDuration", "AttackSpeedMultiplier",
                  "DamageTakenMultiplier", "Tier", "ShieldPercent"],
    "UnitUpgrades.csv": ["Level", "SquadMember", "Cost"],
    "Combat.csv": ["Value"],
    "Core.csv": ["Level", "Cost", "SpawnInterval"],
    "Neutrals.csv": ["Along", "Health", "Armor", "Shield", "Width", "Height", "TurretDamage", "TurretInterval",
                     "TurretRange", "TurretProjectileSpeed", "TurretSplashRadius", "TurretAccuracy", "RespawnTime"],
}

CARD_TYPES = {"building", "upgrade", "tactic", "spell", "resource"}


def main():
    tables = {}
    for file_name in ["Units.csv", "Buildings.csv", "Cards.csv", "Decks.csv", "UnitUpgrades.csv", "Combat.csv",
                      "Core.csv", "Neutrals.csv"]:
        rows = load(file_name)
        if rows is None:
            problem(file_name, 0, "is missing")
            rows = []
        tables[file_name] = rows

    # Numbers that aren't numbers.
    for file_name, columns in NUMERIC.items():
        for row in tables[file_name]:
            for column in columns:
                value = row.get(column, "")
                if value and not is_number(value):
                    problem(file_name, row["_row"], f'{column} should be a number, not "{value}"')

    # Duplicate names.
    for file_name in ["Units.csv", "Buildings.csv", "Cards.csv"]:
        seen = {}
        for row in tables[file_name]:
            key = row.get("Name", "").lower()
            if not key:
                problem(file_name, row["_row"], "has no Name")
            elif key in seen:
                problem(file_name, row["_row"], f'"{row["Name"]}" is also on row {seen[key]}')
            else:
                seen[key] = row["_row"]

    units = names(tables["Units.csv"])
    buildings = names(tables["Buildings.csv"])
    cards = names(tables["Cards.csv"])
    rules = {row["Rule"].lower(): row["Value"] for row in tables["Combat.csv"] if row.get("Rule")}

    for row in tables["Buildings.csv"]:
        unit = row.get("Unit", "")
        if unit and unit.lower() not in units:
            problem("Buildings.csv", row["_row"], f'Unit "{unit}" isn\'t in Units.csv')

    # Cards: types, building links, and the Excel fill-down check.
    for row in tables["Cards.csv"]:
        card_type = row.get("Type", "").lower()
        building = row.get("Building", "")
        if card_type not in CARD_TYPES:
            problem("Cards.csv", row["_row"], f'Type should be Building, Upgrade, Tactic or Resource, not "{row.get("Type", "")}"')
        if building and building.lower() not in buildings:
            problem("Cards.csv", row["_row"], f'Building "{building}" isn\'t in Buildings.csv')
        if building and card_type and card_type != "building":
            problem("Cards.csv", row["_row"], f'{row["Name"]} names a building but its Type is {row["Type"]} '
                                              "(an Excel fill-down? the game treats it as a Building)")
        if card_type == "building" and not building:
            problem("Cards.csv", row["_row"], f'{row["Name"]} is a Building card with no Building')
        effect_unit = row.get("EffectUnit", "")
        if effect_unit and effect_unit.lower() not in units:
            problem("Cards.csv", row["_row"], f'EffectUnit "{effect_unit}" isn\'t in Units.csv')

    for row in tables["UnitUpgrades.csv"]:
        unit = row.get("Unit", "")
        if unit.lower() not in units:
            problem("UnitUpgrades.csv", row["_row"], f'Unit "{unit}" isn\'t in Units.csv')

    for row in tables["Neutrals.csv"]:
        reward = row.get("Reward", "")
        if reward and reward.lower() not in cards:
            problem("Neutrals.csv", row["_row"], f'Reward "{reward}" isn\'t in Cards.csv')

    for row in tables["Core.csv"]:
        for unit in [name.strip() for name in row.get("Units", "").split(",") if name.strip()]:
            if unit.lower() not in units:
                problem("Core.csv", row["_row"], f'Unit "{unit}" isn\'t in Units.csv')

    # Decks: names, which deck each card belongs in, and sizes.
    def spawns_units(card_name):
        card = cards.get(card_name.lower())
        if not card or not card.get("Building"):
            return False
        building = buildings.get(card["Building"].lower())
        return bool(building and building.get("Unit"))

    counts = {"unit": 0, "support": 0}
    for row in tables["Decks.csv"]:
        deck = row.get("Deck", "").lower()
        if deck == "resource":
            deck = "support"
        card = row.get("Card", "")
        copies = row.get("Copies", "1") or "1"
        if deck not in counts:
            problem("Decks.csv", row["_row"], f'Deck should be Unit or Support, not "{row.get("Deck", "")}"')
            continue
        if card.lower() not in cards:
            problem("Decks.csv", row["_row"], f'Card "{card}" isn\'t in Cards.csv')
            continue
        if not is_number(copies):
            problem("Decks.csv", row["_row"], f'Copies should be a number, not "{copies}"')
            continue
        if (deck == "unit") != spawns_units(card):
            right = "Unit" if spawns_units(card) else "Support"
            problem("Decks.csv", row["_row"], f"{card} belongs in the {right} deck")
        counts[deck] += int(float(copies))

    def rule(name, default):
        value = rules.get(name.lower(), "")
        return int(float(value)) if value and is_number(value) else default

    unit_size = rule("DeckSize", 20)
    support_size = rule("SupportDeckSize", 12)
    if counts["unit"] != unit_size:
        problem("Decks.csv", 0, f"the starter Unit deck has {counts['unit']} cards; Combat.csv DeckSize says {unit_size}")
    if counts["support"] != support_size:
        problem("Decks.csv", 0, f"the starter Support deck has {counts['support']} cards; Combat.csv SupportDeckSize says {support_size}")

    if problems:
        print(f"Data check found {len(problems)} problem(s):")
        for line in problems:
            print("  - " + line)
        return 1
    print("Data check: all CSVs look good.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
