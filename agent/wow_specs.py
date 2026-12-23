"""World of Warcraft's specs by their numbers, as the combat log and the addons write them."""
from __future__ import annotations

SPECS = {  # id: (class, spec, role)
    62: ("mage", "arcane", "dps"), 63: ("mage", "fire", "dps"), 64: ("mage", "frost", "dps"),
    65: ("paladin", "holy", "healer"), 66: ("paladin", "protection", "tank"), 70: ("paladin", "retribution", "dps"),
    71: ("warrior", "arms", "dps"), 72: ("warrior", "fury", "dps"), 73: ("warrior", "protection", "tank"),
    102: ("druid", "balance", "dps"), 103: ("druid", "feral", "dps"), 104: ("druid", "guardian", "tank"),
    105: ("druid", "restoration", "healer"), 250: ("death-knight", "blood", "tank"), 251: ("death-knight", "frost", "dps"),
    252: ("death-knight", "unholy", "dps"), 253: ("hunter", "beast-mastery", "dps"), 254: ("hunter", "marksmanship", "dps"),
    255: ("hunter", "survival", "dps"), 256: ("priest", "discipline", "healer"), 257: ("priest", "holy", "healer"),
    258: ("priest", "shadow", "dps"), 259: ("rogue", "assassination", "dps"), 260: ("rogue", "outlaw", "dps"),
    261: ("rogue", "subtlety", "dps"), 262: ("shaman", "elemental", "dps"), 263: ("shaman", "enhancement", "dps"),
    264: ("shaman", "restoration", "healer"), 265: ("warlock", "affliction", "dps"), 266: ("warlock", "demonology", "dps"),
    267: ("warlock", "destruction", "dps"), 268: ("monk", "brewmaster", "tank"), 269: ("monk", "windwalker", "dps"),
    270: ("monk", "mistweaver", "healer"), 577: ("demon-hunter", "havoc", "dps"), 581: ("demon-hunter", "vengeance", "tank"),
    1467: ("evoker", "devastation", "dps"), 1468: ("evoker", "preservation", "healer"), 1473: ("evoker", "augmentation", "dps"),
    1480: ("demon-hunter", "devourer", "dps")}


def pretty(number: int) -> tuple[str, str]:
    """(class, "Arms Warrior")."""
    cls, spec, _ = SPECS.get(number, ("", "", ""))
    return cls, f"{spec} {cls}".replace("-", " ").title() if cls else "Unknown"
