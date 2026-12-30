#!/usr/bin/env python3
"""The car's settings page against Nina Live's (plugins/settings/web/live/, which is hers to the byte): //tests/node-plugin:settings_drift_test.

The car has a page of its own, so what Live's cards come to have with a later copy of hers does not come by itself. This reads, as text, which cards
Live's settings page has, and of each that the car has too the actions it asks for (act("NAME"), do) and the preferences and choices it knows, and
finds each in our page, or below with the reason why the car has it not. A new one is named, and so is one below that Live has no more.

    drift.py LIVE_FILE... OWN_FILE...
"""
import pathlib
import re
import sys

# Live's cards whose words have to be in our page, and those that the car has not.
CARDS = ["nina-plugins-card", "nina-persona-card", "nina-settings-card", "nina-bubble-card", "nina-plugin-settings-card"]
LEFT_CARDS = {
    "nina-setup-card": "a card that only a host has: the car is set up at the station",
    "nina-models-card": "the car has no task runner whose models are chosen (ruled 25 December 2026)",
    "nina-narration-settings-card": "a card that only a host has",
    "nina-backups-card": "a card that only a host has",
}
# What the car's plugins have in place of hers: IVI Core's operations (ivx.call).
INSTEAD = {
    "plugin_install": "plugin_install", "plugin_uninstall": "plugin_remove", "plugin_market_update": "market_refresh", "plugin_config": "settings_of", "plugin_test": "plugins",
}
LEFT = {
    "plugin_market_add": "the car's plugins come from its ground station alone",
    "plugin_market_remove": "the car's plugins come from its ground station alone",
    "plugin_switch": "the car has no switch for a plugin yet (the owner, 29 December 2026: left out)",
}


def words(text, card):
    """The actions and preferences that a card of Live's names."""
    found = re.findall(r"\bact\(\s*[\"'`](\w+)", text) + re.findall(r"\bprefs\??\.(\w+)", text) + re.findall(r"\bprefs\(\s*\{\s*(\w+)", text) + re.findall(r"\bchoices\??\.(\w+)", text)
    if card == "nina-bubble-card":      # it keeps her preferences as this.p
        found += re.findall(r"\bthis\.p\.(\w+)", text)
    return set(found)


def live(files):
    """By each card's name its words, and the cards of her settings page."""
    text = "\n".join(files[name] for name in sorted(files))
    classes = {name: body for name, body in re.findall(r"^class (\w+) extends \w+ \{\n(.*?)^\}", text, re.S | re.M)}
    cards = {tag: words(classes.get(name, ""), tag) for tag, name in re.findall(r"customElements\.define\(\"([\w-]+)\", (\w+)\)", text)}
    page = re.search(r"\[\"nina-setup-card\", \{\}\].*?\]\]", files["nina-pages.js"], re.S)
    return cards, set(re.findall(r"\"(nina-[\w-]+-card)\"", page[0])) if page else set()


def faults(files, own):
    cards, page = live(files)
    out = []
    if not page:
        return ["nina-pages.js: the list of her settings page is not found: how is it written now?"]
    out += [f"{card}: a card of Live's settings page that the car's has not: add it, or say why not in LEFT_CARDS" for card in sorted(page - set(CARDS) - set(LEFT_CARDS))]
    out += [f"{card}: in LEFT_CARDS, and Live's settings page has it no more" for card in sorted(set(LEFT_CARDS) - page)]
    seen = set()
    for card in CARDS:
        if not cards.get(card):
            out.append(f"{card}: none of its actions is found: how is it written now?")
        for word in sorted(cards.get(card, ())):
            seen.add(word)
            if word in LEFT:
                continue
            ours = INSTEAD.get(word, word)
            if not re.search(rf"[\"'`]{ours}[\"'`]|\bprefs\.{ours}\b|\bchoices\.{ours}\b|\{{{ours}:", own):
                out.append(f"{word}: {card} has it and the car's settings page has not: add it, or say why not in LEFT")
    out += [f"{word}: named here, and no card of Live's has it any more" for word in sorted((set(LEFT) | set(INSTEAD)) - seen)]
    return out


def main():
    paths = [pathlib.Path(name) for name in sys.argv[1:]]
    files = {p.name: p.read_text() for p in paths if "live" in p.parts and p.suffix == ".js"}
    own = "\n".join(re.sub(r"(?<!:)//.*", "", p.read_text()) for p in paths if "live" not in p.parts)
    # It has to see a new action, a new preference and a new card.
    text = files["nina-cards.js"]
    for new, name in (({"nina-cards.js": text.replace('P.act("greet"', 'P.act("greet_loudly"', 1)}, "greet_loudly"),
                      ({"nina-cards.js": text.replace("s.prefs?.noise_filter", "s.prefs?.noise_gate", 1)}, "noise_gate"),
                      ({"nina-pages.js": files["nina-pages.js"].replace('["nina-backups-card", {}]', '["nina-backups-card", {}], ["nina-lamps-card", {}]', 1)}, "nina-lamps-card")):
        if not any(name in one for one in faults(files | new, own)):
            sys.exit(f"drift.py does not see a new {name}")
    wrong = faults(files, own)
    cards, page = live(files)
    print(f"{len(page)} cards on Live's settings page, {len(LEFT_CARDS)} left out; {len(set().union(*(cards[c] for c in CARDS)))} actions and preferences, {len(LEFT)} left out")
    sys.exit("\n".join(wrong) if wrong else 0)


if __name__ == "__main__":
    main()
