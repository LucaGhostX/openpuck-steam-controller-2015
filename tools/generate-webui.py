"""Generate self-contained, separately navigable WebHID pages."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
template = (root / "tools/webui.template.html").read_text()
for filename, excluded, title, subtitle, link, label in [
    ("index.html", "diagnostics", "OpenPuck Configurator",
     "Steam Controller 2015 · Live input and settings.", "diagnostics.html", "Open diagnostics"),
    ("diagnostics.html", "config", "OpenPuck Configurator — Diagnostics",
     "Steam Controller 2015 · USB and trackpad diagnostics.", "index.html", "Back to configurator"),
]:
    result = re.sub(rf"<!-- {excluded}:start -->.*?<!-- {excluded}:end -->\n", "", template, flags=re.S)
    result = re.sub(r"<!-- (?:config|diagnostics):(?:start|end) -->\n", "", result)
    for key, value in [("TITLE", title), ("SUBTITLE", subtitle), ("LINK", link), ("LINK_TEXT", label)]:
        result = result.replace(f"@@{key}@@", value)
    path = root / "web" / filename
    if "--check" in sys.argv:
        if path.read_text() != result:
            raise SystemExit(f"Out of date: {path}")
    else:
        path.write_text(result)
