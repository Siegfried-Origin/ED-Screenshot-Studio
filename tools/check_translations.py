"""Checks the translations of the interface against the texts of the code.

Lists, for each catalog (src/app/Translation*.cpp):
- the texts without a translation, which are shown in English;
- the translations of texts which are no longer in the code;
- the formats whose arguments differ from the ones of the English text.

Texts are found in the calls to tr(), trLabel(), trItems(), trPrefix() and
countText(), and in the tables of names which are translated when they are shown (see TABLES).

Usage: python tools/check_translations.py
"""

import re
import sys
from pathlib import Path

SOURCES = Path(__file__).resolve().parent.parent / "src"

# A literal, or several ones in a row
LITERAL = r'"(?:[^"\\]|\\.)*"'
LITERALS = rf"{LITERAL}(?:\s*{LITERAL})*"

# Translated when shown: names of the built-in presets, name of the settings in
# the history, crop ratios, sections of the panels, colors of the mixer, errors.
TABLES = {
    "app/BuiltInPresets.cpp": [rf"\{{ ({LITERAL}),\s*\w+\(\) \}}"],
    "app/ImageSettings.cpp": [
        rf"visit\({LITERAL},\s*({LITERAL})",
        rf"{LITERAL}, ({LITERAL}), {LITERAL}, ({LITERAL}), {LITERAL}, ({LITERAL})",
        rf"(?:return|name =)[^;\n]*?({LITERAL})(?: : ({LITERAL}))?;",
    ],
    "app/ImageViewer.cpp": [rf"\{{ ({LITERAL}),\s*-?[\d.]+f,\s*-?[\d.]+f \}}"],
    "app/GUI.cpp": [
        rf"controlsSection\([^;]*?({LITERAL})",
        rf"toolButton\(ICON_MD_\w+, ({LITERAL}), ({LITERAL})",
        rf"MixerTab\{{ ({LITERAL})",
        rf"setAdjustments\([^;]*?({LITERAL})",
        rf"_editName = ({LITERAL})",
        rf"^    ({LITERAL})(?:, ({LITERAL}))(?:, ({LITERAL}))(?:, ({LITERAL}))(?:, ({LITERAL}))(?:, ({LITERAL}))(?:, ({LITERAL}))(?:, ({LITERAL}))$",
    ],
    "app/ToneCurveEditor.cpp": [rf"curveItem\(({LITERAL})"],
    "app/HistogramView.h": [rf"\s({LITERAL}),?(?=[^;]*\}};)"],
    "app/ToneCurveEditor.h": [rf"\s({LITERAL}),?(?=[^;]*\}};)"],
    "app/CompositionGrid.cpp": [rf"return ({LITERAL});"],
    "app/EditHistory.cpp": [rf"push_back\(\{{ ({LITERAL})"],
}

# Shown in the error popup. The errors of the startup and of the network are not
# translated: the first ones come too early, the other ones are only logged.
ERROR_FILES = re.compile(r"(?:app/(?!GUIBase|UpdateChecker)|io/(?!Http)|vkutils/util)")
ERROR = rf"(?:runtime_error|setErrorMessage)\(({LITERALS})"

ESCAPES = {"n": "\n", "t": "\t", "0": "\0", '"': '"', "\\": "\\"}


def unescape(literals):
    """Text of C++ string literals, without their quotes and escapes."""
    text = b""

    for literal in re.findall(LITERAL, literals):
        content = literal[1:-1]

        for match in re.finditer(r"\\x([0-9a-fA-F]+)|\\0(?:00)?|\\(.)|([^\\]+)", content, re.S):
            if match[1]:
                text += bytes([int(match[1], 16)])
            elif match[2]:
                text += ESCAPES[match[2]].encode()
            elif match[3]:
                text += match[3].encode()
            else:
                text += b"\0"

    return text.decode()


def strip_comments(code):
    return re.sub(rf"({LITERAL})|//[^\n]*|/\*.*?\*/", lambda m: m[1] or "", code, flags=re.S)


def call_arguments(code, function):
    """Arguments of the calls to a function, as source code."""
    for match in re.finditer(rf"\b{function}\(", code):
        depth = 1
        end = match.end()

        while depth and end < len(code):
            literal = re.compile(LITERAL).match(code, end)

            if literal:
                end = literal.end()
                continue

            depth += {"(": 1, ")": -1}.get(code[end], 0)
            end += 1

        yield code[match.end():end - 1]


def used_texts():
    """English texts of the code, with the file each one was found in."""
    texts = {}

    for path in sorted(SOURCES.rglob("*.cpp")) + sorted(SOURCES.rglob("*.h")):
        name = path.relative_to(SOURCES).as_posix()

        if name.startswith("app/Translation"):
            continue

        code = strip_comments(path.read_text(encoding="utf-8-sig"))

        def add(literals):
            text = unescape(literals)

            if text:
                texts.setdefault(text, name)

        for function in ("tr", "trLabel", "trPrefix", "trItems", "countText"):
            for arguments in call_arguments(code, function):
                for literals in re.findall(LITERALS, arguments):
                    if function == "trItems":
                        for item in unescape(literals).split("\0"):
                            if item:
                                texts.setdefault(item, name)
                    elif function == "trLabel":
                        add('"' + literals[1:-1].split("##")[0] + '"')
                    else:
                        add(literals)

        errors = [ERROR] if ERROR_FILES.match(name) else []

        for pattern in TABLES.get(name, []) + errors:
            for match in re.finditer(pattern, code, re.M):
                for literals in filter(None, match.groups()):
                    add(literals)

    return texts


def catalog_texts(path):
    code = strip_comments(path.read_text(encoding="utf-8-sig"))
    entries = re.findall(rf"\{{\s*({LITERALS}),\s*({LITERALS})\s*\}}", code)

    return {unescape(text): unescape(translation) for text, translation in entries}


def format_arguments(text):
    return re.findall(r"%[-+ #0-9.]*(?:hh|h|ll|l|z)?([a-zA-Z])", text.replace("%%", ""))


def main():
    used = used_texts()
    success = True

    for path in sorted((SOURCES / "app").glob("Translation?*.cpp")):
        catalog = catalog_texts(path)
        print(f"{path.name}: {len(catalog)} translations, {len(used)} texts in the code")

        for text, name in used.items():
            if text not in catalog and re.search(r"[A-Za-z]{2}", text):
                print(f"  missing    {text!r} ({name})")
                success = False

        for text, translation in catalog.items():
            if text not in used:
                print(f"  unused     {text!r}")

            if format_arguments(text) != format_arguments(translation):
                print(f"  arguments  {text!r}")
                success = False

    return 0 if success else 1


if __name__ == "__main__":
    sys.exit(main())
