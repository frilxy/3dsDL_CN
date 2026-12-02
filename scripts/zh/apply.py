#!/usr/bin/env python3
"""Applies zh/zh.tsv to the working tree.

The source stays upstream's own; the Chinese lives in the catalog. To follow a
new upstream release, merge it as usual and run this again: every block the
catalog no longer matches is listed, and those are the only things to fix.

    python3 scripts/zh/apply.py            # translate in place
    python3 scripts/zh/apply.py --check    # report what no longer matches
    python3 scripts/zh/apply.py --reverse  # back to upstream's English

Exit status is 1 under --check when a block did not apply, which is what CI
and a maintainer want to see after an upstream merge.
"""

import argparse
import re
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
CATALOG = ROOT / "zh" / "zh.tsv"
STRINGS = ROOT / "zh" / "strings.tsv"
WEB = ROOT / "zh" / "web.tsv"
WEB_CODE = ROOT / "zh" / "web-code.tsv"
# 字符串级替换只作用在这些调用/字段所在行，避免误改日志字段、协议常量等。
# 字符串级替换跳过这些行：日志字段、事件键、协议常量，它们不是界面文案。
NON_UI = re.compile(r"logging::|eventlog::|crash::|\"log\"|json::")
SUFFIX = ROOTSUFFIX = ROOT / "zh" / "VERSION_SUFFIX"


def unescape(text):
    out = []
    index = 0
    while index < len(text):
        char = text[index]
        if char != "\\":
            out.append(char)
            index += 1
            continue
        index += 1
        if index == len(text):
            out.append("\\")
            break
        code = text[index]
        out.append({"t": "\t", "n": "\n", "r": "\r", "\\": "\\"}.get(code, code))
        index += 1
    return "".join(out)


def escape(text):
    return (text.replace("\\", "\\\\").replace("\t", "\\t")
            .replace("\n", "\\n").replace("\r", "\\r"))


def load():
    entries = []
    for number, line in enumerate(CATALOG.read_text("utf-8").splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) != 3:
            raise SystemExit(f"zh.tsv:{number}: expected 3 columns, got {len(parts)}")
        entries.append((parts[0], unescape(parts[1]), unescape(parts[2])))
    return entries


def version(apply_now):
    """Marks the build as this fork's, so an update never looks like upstream."""
    path = ROOT / "VERSION"
    original = path.read_text("utf-8").strip()
    if not SUFFIX.exists():
        return None
    suffix = SUFFIX.read_text("utf-8").strip()
    if not suffix:
        return None
    base = original.split("-")[0]
    if apply_now:
        path.write_text(f"{base}-{suffix}\n", "utf-8")
    return f"{base}-{suffix}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true",
                        help="report unmatched blocks instead of writing")
    parser.add_argument("--reverse", action="store_true",
                        help="turn the translations back into upstream's English")
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args()

    entries = load()
    if args.reverse:
        entries = [(path, new, old) for path, old, new in entries]

    # Longest blocks first: a wide block that already covers a smaller one
    # must claim its text before the smaller block does, or the smaller one
    # would rewrite it back out of context.
    grouped = {}
    for path, old, new in entries:
        grouped.setdefault(path, []).append((old, new))

    files = {}
    unmatched = []
    for path, blocks in grouped.items():
        target = ROOT / path
        if not target.exists():
            for old, _ in blocks:
                unmatched.append((path, old, "missing file"))
            continue
        text = target.read_text("utf-8")
        for old, new in sorted(blocks, key=lambda block: -len(block[0])):
            if text.count(old):
                text = text.replace(old, new)
            elif new not in text:
                unmatched.append((path, old, "not found"))
        files[path] = text

    # 字符串级替换：上游重构代码后整块替换常常对不上，但文案本身还在。
    # 块先应用（它们产出的已是中文），再按最长优先替换剩下的英文串。
    string_pairs = []
    if STRINGS.exists():
        for line in STRINGS.read_text("utf-8").splitlines():
            if not line or line.startswith("#") or "\t" not in line:
                continue
            english, chinese = line.split("\t")[:2]
            string_pairs.append((unescape(english), unescape(chinese)))
        string_pairs.sort(key=lambda pair: -len(pair[0]))
        for target in sorted(ROOT.glob("source/**/*.cpp")) + sorted(
                ROOT.glob("source/**/*.hpp")):
            # 网页端走 zh/web.tsv：那里的 HTML 属性（type="file" 之类）不能碰，
            # 否则文件选择框会失效，上传按钮点了没反应。
            if target.name == "remote_page.cpp":
                continue
            text = files.get(str(target.relative_to(ROOT)))
            if text is None:
                text = target.read_text("utf-8")
            lines = text.split("\n")
            for index, line in enumerate(lines):
                if NON_UI.search(line):
                    continue
                for english, chinese in string_pairs:
                    quoted = '"' + english + '"'
                    if quoted in line:
                        line = line.replace(quoted, '"' + chinese + '"')
                lines[index] = line
            text = "\n".join(lines)
            files[str(target.relative_to(ROOT))] = text

    # 网页端整块在 C++ 原始字符串里。只替换「显示位置」的文本：HTML 文本节点、
    # aria-label/title/placeholder 的属性值、以及 add('标签', ...) 的第一个参数。
    # 不能整词替换整份文件——键盘键名（'Home'、'Delete'）和 type="file" 之类
    # 的属性值也长一样，替换了会让按钮和快捷键失效。
    if WEB.exists():
        target = ROOT / "source/core/remote_page.cpp"
        if target.exists():
            text = files.get(str(target.relative_to(ROOT))) or target.read_text("utf-8")
            pairs = []
            for line in WEB.read_text("utf-8").splitlines():
                if not line or line.startswith("#") or "\t" not in line:
                    continue
                english, chinese = line.split("\t")[:2]
                pairs.append((unescape(english), unescape(chinese)))
            pairs.sort(key=lambda pair: -len(pair[0]))
            for english, chinese in pairs:
                word = re.escape(english)
                pattern = (r"(?<![A-Za-z])(?:" + word + r")(?![A-Za-z])")
                # 文本节点
                text = re.sub(r">" + pattern + r"<", ">" + chinese + "<", text)
                # 属性值
                for attribute in ("aria-label", "title", "placeholder"):
                    text = re.sub(attribute + r'="' + pattern + r'"',
                                  attribute + '="' + chinese + '"', text)
                # 菜单项：add('标签', 动作, ...)
                text = re.sub(r"add\('" + pattern + r"',",
                              "add('" + chinese + "',", text)
            files[str(target.relative_to(ROOT))] = text

    # 网页里由 JS 拼出来的标签（三元表达式里选词），整行替换，行号变了就对不上，
    # 由下面的检查报出来，不会悄悄失效。
    if WEB_CODE.exists():
        target = ROOT / "source/core/remote_page.cpp"
        if target.exists():
            text = files.get(str(target.relative_to(ROOT))) or target.read_text("utf-8")
            for number, line in enumerate(WEB_CODE.read_text("utf-8").splitlines(), 1):
                if not line or line.startswith("#") or "\t" not in line:
                    continue
                english, chinese = line.split("\t")[:2]
                english, chinese = unescape(english), unescape(chinese)
                if english not in text:
                    unmatched.append(("source/core/remote_page.cpp", english, "not found"))
                    continue
                text = text.replace(english, chinese)
            files[str(target.relative_to(ROOT))] = text

    applied = len(entries) - len(unmatched)
    if not args.check:
        for path, text in files.items():
            if text is not None:
                (ROOT / path).write_text(text, "utf-8")
        marked = version(apply_now=not args.reverse)
    else:
        marked = version(apply_now=False)

    if not args.quiet:
        print(f"zh: {applied}/{len(entries)} blocks applied"
              + (f", version {marked}" if marked else ""))
        for path, old, why in unmatched:
            first = old.split("\n")[0]
            print(f"  {why}: {path}: {first[:100]}")

    if args.check and unmatched:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
