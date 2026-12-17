"""Check the embedded modern UI catalogs against the C++ source and shipped locales."""
import ast
from collections import Counter
import json
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
MODERN = ROOT / "src/modern"
STRING = r'R"([^\s()\\]*)\(.*?\)\1"|"(?:\\.|[^"\\])*"'
TOKEN = re.compile(r"//[^\n]*|/\*.*?\*/|'(?:\\.|[^'\\])*'|" + STRING + r"|\w+|::|[^\s]", re.S)
PLACEHOLDER = re.compile(r"%L?\d+|%n|HH:MM:SS")


def literal(tokens, i):
    if tokens[i:i + 2] == ["QStringLiteral", "("]:
        i += 2
    parts = []
    while i < len(tokens) and tokens[i].startswith('"'):
        parts.append(ast.literal_eval(tokens[i]))
        i += 1
    return "".join(parts)


def keys_in(source):
    tokens = [m.group(0) for m in TOKEN.finditer(source) if not m.group(0).startswith(("//", "/*"))]
    keys = set()
    for i, t in enumerate(tokens):
        if tokens[i:i + 4] == ["QObject", "::", "tr", "("]:
            key = literal(tokens, i + 4)
        elif tokens[i:i + 4] == ["QT_TRANSLATE_NOOP", "(", '"QObject"', ","]:
            key = literal(tokens, i + 4)
        elif t == "relabel" and tokens[i + 1:i + 2] == ["("]:
            # The third argument may be a bare literal instead of QObject::tr().
            j = i + 2
            commas = depth = 0
            while j < len(tokens) and commas < 2:
                if tokens[j] == ")" and depth == 0:
                    break
                if tokens[j] == "," and depth == 0:
                    commas += 1
                depth += (tokens[j] == "(") - (tokens[j] == ")")
                j += 1
            key = literal(tokens, j) if commas == 2 else ""
        else:
            continue
        if key:
            keys.add(key)
    return keys


def check():
    keys = set().union(*(keys_in(p.read_text(encoding="utf-8")) for p in MODERN.glob("*.cpp")))
    languages = {p.stem for p in (ROOT / "translations").glob("*.qm")} - {"en_US"}
    resources = {node.text for node in ET.parse(MODERN / "modern.qrc").iter("file")}
    errors = []
    for res in sorted(r for r in resources if r):
        if not (MODERN / res).is_file():
            errors.append(f"{res}: missing resource file")
    if None in resources:
        errors.append("modern.qrc: empty <file> entry")
    for p in (MODERN / "i18n").glob("*.json"):
        if p.stem not in languages:
            errors.append(f"{p.name}: unknown language")
    for lang in sorted(languages):
        name = f"i18n/{lang}.json"
        if name not in resources:
            errors.append(f"{name}: missing resource entry")
        try:
            data = json.loads((MODERN / name).read_text(encoding="utf-8"))
        except (OSError, ValueError) as err:
            errors.append(f"{name}: {err}")
            continue
        if not isinstance(data, dict):
            errors.append(f"{name}: expected a JSON object")
            continue
        for key in sorted(keys - data.keys()):
            errors.append(f"{name}: missing {key!r}")
        for key in sorted(data.keys() - keys):
            errors.append(f"{name}: unknown {key!r}")
        for key, value in data.items():
            if not isinstance(value, str) or not value.strip():
                errors.append(f"{name}: empty or invalid value for {key!r}")
            elif Counter(PLACEHOLDER.findall(key)) != Counter(PLACEHOLDER.findall(value)):
                errors.append(f"{name}: placeholder mismatch for {key!r}")
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    print(f"Validated {len(keys)} keys in {len(languages)} languages.")
    return 0


if __name__ == "__main__":
    sys.exit(check())
