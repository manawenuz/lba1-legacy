"""encoding.py: the tree's text encoding, checked and mended.

    encoding.py check [file...]
    encoding.py escape file...

Adeline wrote the sources in code page 437, which 2315121 turned into
UTF-8 and 5eeb7f5 mended, and in which LBA.EXE holds its strings. The
tree keeps its text in UTF-8, and each string or character literal
holding a character outside ASCII as its code page 437 bytes: octal
escapes in C ("Fran\\207ais"), byte values in assembly (0E1h), so that
a build gives the bytes LBA.EXE holds. AIL/32's files (KEPT) keep the
code page 437 of John Miles' release.

check reads each file named, or every file of the tree (git ls-files),
and prints a line for each fault: a text that is not UTF-8, a byte order
mark, a sequence of a double conversion (UTF-8 read again as code page
437 or 1252), and a character outside ASCII in a literal. The binaries
(the extensions of BINARY) and KEPT's files are passed by. It is silent
and exits 0 when the tree is clean.

escape rewrites each file named with its literals escaped as above.
"""
import os
import re
import subprocess
import sys

BINARY = (".ico", ".bmp", ".gif", ".png", ".pcx", ".gph")
KEPT = ("lib386/lib_midi/ail32/",)
CSRC = (".c", ".cpp", ".h")
ASRC = (".asm", ".inc")
MOJIBAKE = re.compile("Γ[òôÇ]|Ã[\u0080-ÿ]|"
                      "â[€•\u0080-¿]|Â[ -¿]")
INCLUDE = re.compile(r"#\s*include")
COMMENT = re.compile(r"\s*comment\s+(\S)", re.I)


def fail(msg):
    sys.stderr.write("encoding.py: %s\n" % msg)
    sys.exit(1)


def cp437(ch):
    """ch's byte in code page 437."""
    try:
        return ch.encode("cp437")[0]
    except UnicodeEncodeError:
        fail("%r has no byte in code page 437" % ch)


def cliterals(text):
    """The spans (start, end) of the C and C++ string and character
    literals of text, between their quotes."""
    out = []
    i, n = 0, len(text)
    while i < n:
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif text[i] == "#" and INCLUDE.match(text, i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text[i] in "\"'":
            q = text[i]
            j = i + 1
            while j < n and text[j] != q and text[j] != "\n":
                if text[j] == "\\":
                    j += 1
                j += 1
            out.append((i + 1, min(j, n)))
            i = j + 1
        else:
            i += 1
    return out


def aliterals(text):
    """The spans of the assembly string literals of text, between their
    quotes, comments left out: a line's text after its semicolon, and a
    COMMENT block, from the directive to the line that holds its
    delimiter again."""
    out = []
    pos = 0
    delim = None
    for line in text.split("\n"):
        if delim is not None:
            if delim in line:
                delim = None
            pos += len(line) + 1
            continue
        m = COMMENT.match(line)
        if m:
            if m.group(1) not in line[m.end():]:
                delim = m.group(1)
            pos += len(line) + 1
            continue
        i = 0
        while i < len(line) and line[i] != ";":
            if line[i] in "\"'":
                j = line.find(line[i], i + 1)
                if j < 0:
                    j = len(line)
                out.append((pos + i + 1, pos + j))
                i = j + 1
            else:
                i += 1
        pos += len(line) + 1
    return out


def literals(path, text):
    p = path.lower()
    if p.endswith(CSRC):
        return cliterals(text)
    if p.endswith(ASRC):
        return aliterals(text)
    return []


def cescape(s):
    """s, its characters outside ASCII as octal escapes of their bytes."""
    out = []
    for ch in s:
        if ord(ch) > 127:
            out.append("\\%03o" % cp437(ch))
        else:
            out.append(ch)
    return "".join(out)


def aescape(q, s):
    """The assembly literal s, quoted by q, its runs of characters
    outside ASCII taken out of the quotes as byte values."""
    parts = []
    run = ""
    for ch in s:
        if ord(ch) > 127:
            if run:
                parts.append(q + run + q)
                run = ""
            parts.append("0%02Xh" % cp437(ch))
        else:
            run += ch
    if run:
        parts.append(q + run + q)
    return ", ".join(parts)


def escape(path, text):
    """text with its literals' characters outside ASCII as their bytes."""
    out = []
    last = 0
    for a, z in literals(path, text):
        s = text[a:z]
        if all(ord(c) < 128 for c in s):
            continue
        if path.lower().endswith(CSRC):
            out.append(text[last:a])
            out.append(cescape(s))
            last = z
        else:
            out.append(text[last:a-1])
            out.append(aescape(text[a-1], s))
            last = z + 1
    out.append(text[last:])
    return "".join(out)


def faults(path, b):
    """The encoding faults of a file's bytes, a message each."""
    if path.lower().endswith(BINARY) or path.startswith(KEPT):
        return []
    out = []
    if b.startswith(b"\xef\xbb\xbf"):
        out.append("a byte order mark")
    try:
        text = b.decode("utf-8")
    except UnicodeDecodeError as e:
        return ["not UTF-8 at byte %d" % e.start]
    for m in MOJIBAKE.finditer(text):
        out.append("line %d: a double conversion %r" % (text.count("\n", 0, m.start()) + 1, m.group()))
    for a, z in literals(path, text):
        if any(ord(c) > 127 for c in text[a:z]):
            out.append("line %d: a literal outside ASCII %r" % (text.count("\n", 0, a) + 1, text[a:z][:40]))
    return out


def git(repo, *args):
    r = subprocess.run(["git", "-C", repo] + list(args), capture_output=True)
    if r.returncode != 0:
        fail("git %s: %s" % (" ".join(args), r.stderr.decode().strip()))
    return r.stdout


def tracked(repo):
    return [p for p in git(repo, "ls-files", "-z").decode().split("\0") if p]


def main(args):
    usage = "usage: encoding.py check [file...] | escape file..."
    if not args:
        fail(usage)
    cmd, rest = args[0], args[1:]
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if cmd == "check":
        bad = 0
        for path in rest or tracked(repo):
            full = path if rest else os.path.join(repo, path)
            for m in faults(path, open(full, "rb").read()):
                print("%s: %s" % (path, m))
                bad += 1
        sys.exit(1 if bad else 0)
    if cmd == "escape":
        for path in rest:
            text = open(path, encoding="utf-8", newline="").read()
            new = escape(path, text)
            if new != text:
                with open(path + ".tmp", "w", encoding="utf-8", newline="") as w:
                    w.write(new)
                os.replace(path + ".tmp", path)
        return
    fail(usage)


if __name__ == "__main__":
    main(sys.argv[1:])
