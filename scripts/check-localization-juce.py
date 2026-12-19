#!/usr/bin/env python3
"""Lists UI strings of the JUCE app that are missing from a translation file.

    scripts/check-localization-juce.py            # checks app/resources/i18n/el.txt
    scripts/check-localization-juce.py el
    scripts/check-localization-juce.py --self-test

A UI string is the first argument of `tr (...)` / `gc::tr (...)` (one string
literal, or adjacent literals that C++ concatenates) in app/gui and app/core,
or a literal marked with `GC_TR_NOOP ("...")` for keys stored in tables.
Exits 1 and prints the missing keys when any is not translated; also reports
placeholders ({1}, {2}…) that differ between a key and its translation.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SOURCE_DIRS = [ROOT / "app" / "gui", ROOT / "app" / "core"]
CALL = re.compile(r'(?<![A-Za-z0-9_])(?:tr|GC_TR_NOOP)\s*\(\s*((?:"(?:[^"\\\n]|\\.)*"\s*)+)')
LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
ENTRY = re.compile(r'^\s*"((?:[^"\\]|\\.)*)"\s*=\s*"((?:[^"\\]|\\.)*)"')


def unescape(text):
    """C++ / JUCE escapes used in keys: \\" \\' \\n \\t \\\\."""
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t", "r": "\r"}.get(m.group(1), m.group(1)), text)


def strip_comments(source):
    # Keep string literals intact: only remove comments outside them.
    out, i = [], 0
    pattern = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|//[^\n]*|/\*.*?\*/', re.S)
    for match in pattern.finditer(source):
        out.append(source[i:match.start()])
        token = match.group(0)
        out.append(token if token[0] in "\"'" else " ")
        i = match.end()
    out.append(source[i:])
    return "".join(out)


def used_keys(source):
    keys = set()
    for match in CALL.finditer(strip_comments(source)):
        keys.add(unescape("".join(LITERAL.findall(match.group(1)))))
    return keys


def translations(text):
    result = {}
    for line in text.splitlines():
        match = ENTRY.match(line)
        if match:
            result[unescape(match.group(1))] = unescape(match.group(2))
    return result


def placeholders(text):
    return sorted(re.findall(r"\{\d+\}", text))


def check(sources, translation_text):
    defined = translations(translation_text)
    used = set()
    for source in sources:
        used |= used_keys(source)
    missing = sorted(k for k in used if k not in defined)
    mismatched = sorted(k for k, v in defined.items() if placeholders(k) != placeholders(v))
    return missing, mismatched


def self_test():
    source = r'''
        auto a = gc::tr ("All Songs");
        auto b = tr ("Mute {1}", name);
        auto c = gc::tr ("Import "
                         "Audio…");
        // tr ("Commented out")
        /* tr ("Block comment") */
        auto d = GC_TR_NOOP ("Quoted \"word\"");
        auto e = str ("Not a call");
        auto f = juce::String ("// not a comment"); auto g = tr ("After");
    '''
    assert used_keys(source) == {"All Songs", "Mute {1}", "Import Audio…", 'Quoted "word"', "After"}, used_keys(source)
    text = '"All Songs" = "Όλα"\n"Mute {1}" = "Σίγαση"\n'
    missing, mismatched = check([source], text)
    assert missing == ["After", "Import Audio…", 'Quoted "word"'], missing
    assert mismatched == ["Mute {1}"], mismatched
    print("check-localization-juce self-test passed")


def main(argv):
    if "--self-test" in argv:
        self_test()
        return 0
    language = argv[1] if len(argv) > 1 else "el"
    translation = ROOT / "app" / "resources" / "i18n" / f"{language}.txt"
    sources = [
        path.read_text(encoding="utf-8")
        for directory in SOURCE_DIRS
        for path in sorted(directory.rglob("*"))
        if path.suffix in {".h", ".cpp"}
    ]
    missing, mismatched = check(sources, translation.read_text(encoding="utf-8"))
    for key in missing:
        print(f"missing: {key}")
    for key in mismatched:
        print(f"placeholders differ: {key}")
    return 1 if missing or mismatched else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
