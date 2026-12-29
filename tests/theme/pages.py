"""A plugin's own pages in the car's palettes (ivx-docs IVX-HMI-DAY §6): what theme_test checks of this tree's plugins and
plugin_look_test of one in a repository of its own, the same rules for both.

- Its own pages (web/*.js, web/*.html; not Live's, web/live/) write no colour: they have the variables of ivx.js.
- live-look.js, Live's cards in the car's palettes, is this folder's live-look.js, the one every plugin has; it writes one
  colour, the dark halo behind words on a picture, as Live's own cards.
"""
import pathlib
import re

HERE = pathlib.Path(__file__).resolve().parent
REFERENCE = HERE / "live-look.js"
NAMED = r"white|black|red|green|blue|gray|grey|yellow|orange|purple|pink|cyan|magenta|brown|silver|gold|navy|teal|lime|maroon"
WEB_COLOUR = re.compile(r"#[0-9a-fA-F]{3,8}\b(?![\w-])|\b(rgba?|hsla?|hwb|lab|lch|oklab|oklch)\(|"
                        rf":\s*({NAMED})\b(?!-)", re.I)
HALO = "--ivx-shadow: rgba(0, 0, 0, .65);"


def own(files):
    """Of the files given, a plugin's own pages."""
    return [f for f in files if f.suffix in (".js", ".html") and f.parent.name in ("web", "template-web") and "live" not in f.parts
            and f.name != "ivx.js"]  # ivx.js: the palettes


def colours(pages):
    """A colour written in an own page: its faults."""
    faults = []
    for f in pages:
        for n, line in enumerate(f.read_text().splitlines(), 1):
            code = re.sub(r"//.*|/\*.*?\*/", "", line) if f.suffix == ".js" else line
            if f.name == "live-look.js":    # its one colour
                code = code.replace(HALO, "")
            if WEB_COLOUR.search(code):
                faults.append(f"{f.parent.parent.name}/{f.name}:{n}: a colour of its own: {line.strip()}")
    return faults


def looks(copies, reference=REFERENCE):
    """Each live-look.js given against the one every plugin has, and that one's rules: its faults."""
    text = pathlib.Path(reference).read_text()
    faults = [f"{c.parent.parent.name}/{c.name} differs from tests/theme/live-look.js: copy that one" for c in copies
              if c.read_text() != text]
    if "#" in re.sub(r"//.*", "", text):
        faults.append("live-look.js writes a colour with #")
    # Words on a picture: accent-text with a dark halo, by day and night alike, and nothing of ours over the picture.
    for rule, want in ((r"\.bg::after \{ background: none !important; \}", True),
                       (r"ha-card:has\(> \.bg > img\) \{ --ivx-text: var\(--ivx-accent-text\);", True),
                       (r"--ivx-shadow: rgba\(0, 0, 0, \.65\); \}", True),
                       (r"\.bg::after \{[^}]*(gradient|veil)", False)):
        if bool(re.search(rule, text)) != want:
            faults.append(f"live-look.js: {'without' if want else 'with'} {rule}")
    return faults
