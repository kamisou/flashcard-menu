#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Renames .nds dumps after the title and region stored inside each file.

The save (.sav) and the cover with the same name follow the game, and the
menu's favorites are updated. Nothing is overwritten.

    python3 rename_games.py /path/to/card            # only shows the plan
    python3 rename_games.py /path/to/card --apply    # renames
    python3 rename_games.py /path/to/card --code     # adds the GameTDB code: [AMCE]
    python3 rename_games.py /path/to/card --undo     # reverts the last --apply
"""
import argparse, csv, os, re, sys

REGIONS = {"E": "USA", "P": "Europe", "J": "Japan", "K": "Korea", "U": "Australia",
           "D": "Germany", "F": "France", "S": "Spain", "I": "Italy"}
COVER_EXTS = (".png", ".jpg", ".jpeg", ".bmp")
LOG = os.path.join("_menu", "rename-log.csv")


def game_name(path, with_code=False):
    """('Title (Region)', game code) from the ROM, or (None, None) if unreadable."""
    with open(path, "rb") as f:
        header = f.read(512)
        if len(header) < 512:
            return None, None
        pos = int.from_bytes(header[0x68:0x6C], "little")
        if pos < 0x200:
            return None, None
        f.seek(pos)
        banner = f.read(0x440)
    if len(banner) < 0x440 or banner[0] not in (1, 2, 3):
        return None, None
    text = banner[0x340:0x440].decode("utf-16-le", "replace").split("\0")[0]
    lines = [s.strip() for s in text.split("\n")[:3] if s.strip()]
    if len(lines) > 1:
        lines = lines[:-1]                       # the last line is the maker
    title = " ".join(lines).replace(": ", " - ")
    title = re.sub(r'[\\/:*?"<>|\x00-\x1f\ufffd]', "", title)   # not allowed on FAT32
    title = re.sub(r"\s+", " ", title).strip(" .")[:80].rstrip(" .")
    if not title:
        return None, None
    region = REGIONS.get(header[0x0F:0x10].decode("latin-1"))
    if header[0x0C:0x10] == b"####":             # homebrew has no game code
        region = None
    code = header[0x0C:0x10].decode("latin-1")
    if not re.fullmatch(r"[A-Z0-9]{4}", code):   # homebrew or damaged header
        code = None
    name = f"{title} ({region})" if region else title
    return (f"{name} [{code}]" if with_code and code else name), code


def plan(root, with_code=False):
    """List of (old, new) paths relative to root, and the files left alone."""
    moves, skipped, claimed = [], [], set()
    covers = os.path.join(root, "covers")
    cover_files = os.listdir(covers) if os.path.isdir(covers) else []
    for folder, dirs, files in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d[0] not in "._$")
        existing = {f.lower(): f for f in files}
        for file in sorted(files):
            stem, ext = os.path.splitext(file)
            if ext.lower() != ".nds" or file[0] in "._" or file.upper() == "BOOT.NDS":
                continue
            path = os.path.join(folder, file)
            base, code = game_name(path, with_code)
            if not base:
                skipped.append(os.path.relpath(path, root))
                continue
            if re.fullmatch(re.escape(base) + r"( \(\d+\))?", stem):
                continue                         # already renamed
            save = existing.get((stem + ".sav").lower())
            number = 1
            while True:
                new = base if number == 1 else f"{base} ({number})"
                wanted = [new + ".nds", new + ".sav"]
                own = {file.lower(), (save or "").lower()}
                if not any((w.lower() in existing and w.lower() not in own)
                           or (folder, w.lower()) in claimed for w in wanted):
                    break
                number += 1
            claimed.update((folder, w.lower()) for w in wanted)

            def move(old_path, new_name):
                new_path = os.path.join(os.path.dirname(old_path), new_name)
                moves.append((os.path.relpath(old_path, root), os.path.relpath(new_path, root)))

            move(path, new + ".nds")
            if save:
                move(os.path.join(folder, save), new + ".sav")
            for cover in cover_files:
                cover_stem, cover_ext = os.path.splitext(cover)
                if code and cover_stem.upper() == code:
                    continue                     # found by code whatever the game is called
                if cover_stem.lower() == stem.lower() and cover_ext.lower() in COVER_EXTS:
                    target = new + cover_ext.lower()
                    if (covers, target.lower()) not in claimed and not os.path.exists(os.path.join(covers, target)):
                        claimed.add((covers, target.lower()))
                        move(os.path.join(covers, cover), target)
                        cover_files = [c for c in cover_files if c != cover]
    return moves, skipped


def update_menu_lists(root, moves):
    renamed = {"/" + a.replace(os.sep, "/"): "/" + b.replace(os.sep, "/") for a, b in moves}
    for name in ("favorites.txt", "last.txt"):
        path = os.path.join(root, "_menu", name)
        if os.path.isfile(path):
            with open(path, encoding="utf-8", errors="surrogateescape") as f:
                lines = f.read().splitlines()
            with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
                f.write("".join(renamed.get(line, line) + "\n" for line in lines))


def rename(root, moves):
    for old, new in moves:
        source, target = os.path.join(root, old), os.path.join(root, new)
        if os.path.exists(target) and not os.path.samefile(source, target):
            sys.exit(f"Stopped: {new} already exists. Nothing was overwritten.")
        os.rename(source, target)
    update_menu_lists(root, moves)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("card", help="root of the SD card, or a folder with games")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--apply", action="store_true", help="rename the files")
    group.add_argument("--undo", action="store_true", help="revert the last --apply")
    parser.add_argument("--code", action="store_true", help="add the game code used by GameTDB")
    args = parser.parse_args()
    if not os.path.isdir(args.card):
        sys.exit(f"Not a folder: {args.card}")
    log = os.path.join(args.card, LOG)

    if args.undo:
        if not os.path.isfile(log):
            sys.exit("Nothing to undo.")
        with open(log, encoding="utf-8", newline="") as f:
            moves = [(new, old) for old, new in reversed(list(csv.reader(f)))]
        rename(args.card, [m for m in moves if os.path.exists(os.path.join(args.card, m[0]))])
        os.remove(log)
        print("Previous names restored.")
        return

    moves, skipped = plan(args.card, args.code)
    for old, new in moves:
        print(f"{old}  ->  {os.path.basename(new)}")
    for path in skipped:
        print(f"{path}: no readable title, left as is")
    if not moves:
        print("Nothing to rename.")
    elif not args.apply:
        print("\nNothing was changed. Run again with --apply to rename.")
    else:
        os.makedirs(os.path.dirname(log), exist_ok=True)
        with open(log, "w", encoding="utf-8", newline="") as f:    # written first, for --undo
            csv.writer(f).writerows(moves)
        rename(args.card, moves)
        print(f"\nDone. To revert: add --undo.")


if __name__ == "__main__":
    main()
