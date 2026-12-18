# main.py: the only file you run.
# Flags: --mode-dump, --mode-extract, --mode-split (combine with commas), --chunk-N, --extractype-header or --extractype-body.
# Runs modes in order dump -> extract -> split, all in memory, then saves to disk.
# Logic lives in dumper.py, extractor.py and splitter.py, which have no prompts.
import contextlib
import json
import os
import signal
import sys
import dumper
import extractor
import splitter
import statreport

MODE_ORDER = ["dump", "extract", "split"]
DEFAULT_CHUNK_KB = 100
VERSION = "2.0"
RED = "\033[91m"
RESET = "\033[0m"


ACTIVE = {"phase": None, "created": []}  # phase = the running step name or None, created = files being written


class StopRequested(Exception):
    pass


# busy: marks a step as running so a signal asks for confirmation, and clears the mark when the step ends. Calls: none.
@contextlib.contextmanager
def busy(phase):
    ACTIVE["phase"] = phase
    try:
        yield
    finally:
        ACTIVE["phase"] = None


# register_file: remembers a file that is about to be written so a stop can remove it. Calls: none.
def register_file(path):
    ACTIVE["created"].append(path)


# on_signal: handles SIGINT and SIGTERM, stops at once when idle, asks y/n when a step is running. Calls: input, sys.exit.
def on_signal(signum, frame):
    if ACTIVE["phase"] is None:
        print("\n⛔ Stopped by user.")
        sys.exit(0)
    answer = input(f"\n⚠️  '{ACTIVE['phase']}' is running. Stop now and clean up? (y/n): ").strip().lower()
    if answer == "y":
        raise StopRequested()
    print("  ▶ Continuing.")


# clean_partial_files: removes every registered file that exists and clears the list. Calls: os.remove.
def clean_partial_files():
    for path in ACTIVE["created"]:
        if os.path.exists(path):
            os.remove(path)
            print(f"  🧹 Removed partial file: {path}")
    ACTIVE["created"].clear()


HISTORY_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "History.txt")
HISTORY_REQUIRED = {
    "dump": ["project", "target"],
    "extract": ["input"],
    "split": ["input", "folder", "chunk"],
    "stat": ["project", "target", "disk"],
}
HISTORY_ORDER = list(HISTORY_REQUIRED)
HISTORY = {"use": False, "pending": {}, "input_path": None}  # use = --path-history given, pending = this run's values


# parse_history_line: returns the record for one History.txt line, or None if it is unknown or corrupted. Calls: none.
def parse_history_line(line):
    try:
        rec = json.loads(line)
    except ValueError:
        return None
    if not isinstance(rec, dict) or rec.get("mode") not in HISTORY_REQUIRED:
        return None
    if any(key not in rec for key in HISTORY_REQUIRED[rec["mode"]]):
        return None
    if rec["mode"] == "split" and not isinstance(rec.get("chunk"), int):
        return None
    return rec


# write_history: rewrites History.txt with one line per mode, in fixed order. Calls: none.
def write_history(records):
    with open(HISTORY_FILE, "w", encoding="utf-8") as f:
        for mode in HISTORY_ORDER:
            if mode in records:
                f.write(json.dumps(records[mode], ensure_ascii=False) + "\n")


# load_history: reads History.txt, drops corrupted lines and rewrites the file if any were dropped. Calls: parse_history_line, write_history.
def load_history():
    records = {}
    if not os.path.exists(HISTORY_FILE):
        return records
    with open(HISTORY_FILE, "r", encoding="utf-8") as f:
        lines = f.read().splitlines()
    dropped = False
    for line in lines:
        if not line.strip():
            continue
        rec = parse_history_line(line)
        if rec is None:
            dropped = True
            continue
        records[rec["mode"]] = rec
    if dropped:
        write_history(records)
        print(f"{RED}⚠️  Corrupted line(s) removed from History.txt.{RESET}")
    return records


# save_history: overwrites the history line for one mode with this run's values. Calls: load_history, write_history.
def save_history(mode, data):
    records = load_history()
    records[mode] = {"mode": mode, **data}
    write_history(records)


# get_history: returns the saved record for a mode, or exits saying there is no history. Calls: load_history.
def get_history(mode):
    rec = load_history().get(mode)
    if rec is None:
        print(f"{RED}⚠️  no history for this mode ({mode}). Run it once without --path-history first.{RESET}")
        sys.exit(0)
    return rec


# save_pending: writes the history line for every mode that finished this run. Calls: save_history.
def save_pending():
    for mode, data in HISTORY["pending"].items():
        save_history(mode, data)
    HISTORY["pending"].clear()


# check_history_modes: in path mode, every mode in the run needs a complete history line, else stop before anything runs. Calls: load_history.
def check_history_modes(modes):
    if not HISTORY["use"]:
        return
    records = load_history()
    needed = [m for m in modes if not (m == "extract" and "dump" in modes)]
    missing = []
    for m in needed:
        rec = records.get(m)
        if rec is None or any(k not in rec for k in HISTORY_REQUIRED[m]):
            missing.append(m)
    last = modes[-1]
    if last != "split" and "output" not in records.get(last, {}) and last not in missing:
        missing.append(last)
    if missing:
        names = ", ".join(missing)
        print(f"{RED}⚠️  no history for mode(s): {names}. Run them once without --path-history first.{RESET}")
        sys.exit(0)


# get_username: reads the name from USER.txt next to main.py, asks and saves it if missing. Calls: ask.
def get_username():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    user_file = os.path.join(script_dir, "USER.txt")

    if os.path.exists(user_file):
        with open(user_file, "r", encoding="utf-8") as f:
            name = f.read().strip()
        if name:
            return name

    name = ask("\n👤 USER.txt missing or empty. Enter your USERNAME:\n> ")
    with open(user_file, "w", encoding="utf-8") as f:
        f.write(name)
    print(f"  💾 Saved username to: {user_file}")
    return name


# expand_home: turns a leading ~ into /home/<username>. Calls: none.
def expand_home(path, username):
    if path == "~" or path.startswith("~/") or path.startswith("~\\"):
        path = "/home/" + username + path[1:]
    return path


# ask: asks until something is typed, or returns default on Enter if one is given. Calls: input.
def ask(prompt, default=None):
    while True:
        val = input(prompt).strip()
        if val:
            return val
        if default is not None:
            return default
        print("  ⚠️  Please enter a value, don't leave it empty.")


# parse_args: reads the flags, returns modes in fixed order, chunk or None, and extract type or None. Calls: none.
def parse_args(argv):
    modes = []
    chunk_kb = None
    extractype = None
    dumptype = None
    for arg in argv:
        if arg.startswith("--mode-"):
            modes += [m.strip() for m in arg[len("--mode-"):].split(",") if m.strip()]
        elif arg.startswith("--chunk-"):
            value = arg[len("--chunk-"):]
            if not value.isdigit() or int(value) <= 0:
                print("invalid chunk size in --chunk-N")
                sys.exit(0)
            chunk_kb = int(value)
        elif arg in ("--extractype-header", "--extractype-body"):
            if extractype is not None:
                print(f"{RED}❌  CORRUPTED FLAGS: --extractype used twice. Use only one.\n💡 Run: python main.py --help to see all flags.{RESET}")
                sys.exit(0)
            extractype = arg[len("--extractype-"):]
        elif arg in ("--dumptype-name", "--dumptype-content"):
            if dumptype is not None:
                print(f"{RED}❌  CORRUPTED FLAGS: --dumptype used twice. Use only one.\n💡 Run: python main.py --help to see all flags.{RESET}")
                sys.exit(0)
            dumptype = arg[len("--dumptype-"):]
        elif arg.startswith(("--info-", "--report-", "--item-")):
            print(f"{RED}❌  CORRUPTED FLAGS: {arg} needs --mode-stat. Remove it.\n💡 Run: python main.py --help to see all flags.{RESET}")
            sys.exit(0)
        else:
            print(f"unknown flag: {arg}")
            sys.exit(0)
    for m in modes:
        if m not in MODE_ORDER:
            print(f"unknown mode: {m}")
            sys.exit(0)
    if not modes:
        print("no mode given. example: python main.py --mode-dump,extract,split")
        sys.exit(0)
    if extractype and "extract" not in modes:
        print(f"{RED}⚠️  WARNING: --extractype-{extractype} needs extract mode. Ignoring it.\n💡 Run: python main.py --help to see all flags.{RESET}")
        extractype = None
    if dumptype and "dump" not in modes:
        print(f"{RED}⚠️  WARNING: --dumptype-{dumptype} needs dump mode. Ignoring it.\n💡 Run: python main.py --help to see all flags.{RESET}")
        dumptype = None
    return [m for m in MODE_ORDER if m in modes], chunk_kb, extractype, dumptype


# ask_chunk: asks the chunk size in KB, Enter means 100. Calls: input.
def ask_chunk():
    val = input(f"\n✂️  Enter chunk size in KB (Enter = {DEFAULT_CHUNK_KB}):\n> ").strip()
    if not val:
        return DEFAULT_CHUNK_KB
    if val.isdigit() and int(val) > 0:
        return int(val)
    print("invalid chunk size")
    sys.exit(0)


# ask_rep_ren: asks replace or rename for an existing file, Enter means replace. Calls: input.
def ask_rep_ren(label):
    while True:
        val = input(f"\n⚠️  '{label}' already exists. Replace or rename? (rep/ren, Enter = rep): ").strip().lower()
        if val in ("", "rep"):
            return "rep"
        if val == "ren":
            return "ren"
        print("  ⚠️  Please answer rep or ren.")


# resolve_output_path: returns a free path in folder, adding _2, _3... when renamed. Calls: ask_rep_ren.
def resolve_output_path(folder, filename):
    base, ext = os.path.splitext(filename)
    path = os.path.join(folder, filename)
    if HISTORY["use"]:
        return path
    n = 1
    while os.path.exists(path):
        if ask_rep_ren(os.path.basename(path)) == "rep":
            return path
        n += 1
        path = os.path.join(folder, f"{base}_{n}{ext}")
    return path


# resolve_split_base: returns a base name whose _part1.txt is free, adding _2, _3... when renamed. Calls: ask_rep_ren.
def resolve_split_base(folder, base):
    if HISTORY["use"]:
        return base
    name = base
    n = 1
    while os.path.exists(os.path.join(folder, f"{name}_part1.txt")):
        if ask_rep_ren(f"{name}_part1.txt") == "rep":
            return name
        n += 1
        name = f"{base}_{n}"
    return name


# read_input: returns the input text, using the default file on Enter if it exists, else asks until a path is typed. Calls: expand_home.
def read_input(username, modes):
    if HISTORY["use"]:
        mode_name = "extract" if "extract" in modes else "split"
        path = get_history(mode_name).get("input")
        if not path or not os.path.isfile(path):
            print(f"{RED}⚠️  no history for this mode ({mode_name}).{RESET}")
            sys.exit(0)
        HISTORY["input_path"] = path
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            return f.read()
    default_name = "dump.txt" if "extract" in modes else "extracted.txt"
    default_path = os.path.join("/home", username, "Downloads", default_name)
    default_ok = os.path.isfile(default_path)
    if default_ok:
        prompt = f"\n📄 Enter the INPUT FILE path (Enter = {default_path}):\n> "
    else:
        prompt = "\n📄 Enter the INPUT FILE path:\n> "
    while True:
        typed = input(prompt).strip()
        if typed:
            path = os.path.normpath(expand_home(typed, username))
            if not os.path.isfile(path):
                print("file not exist")
                sys.exit(0)
            break
        if default_ok:
            path = default_path
            break
        print("  ⚠️  Please enter a value, don't leave it empty.")
    HISTORY["input_path"] = path
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


# take_scope: pulls --scope and its folder name out of argv, returns (name or None, argv without them). Exits red on misuse. Calls: none.
def take_scope(argv):
    if "--scope" not in argv:
        return None, argv
    i = argv.index("--scope")
    if i + 1 >= len(argv) or argv[i + 1].startswith("--"):
        print(f"{RED}❌  CORRUPTED FLAGS: --scope needs a folder name after it.\n💡 Run: python main.py --help to see all flags.{RESET}")
        sys.exit(0)
    name = argv[i + 1]
    rest = argv[:i] + argv[i + 2:]
    is_dump = any(a.startswith("--mode-") and "dump" in a for a in rest)
    if not (is_dump or "--mode-stat" in rest):
        print(f"{RED}❌  CORRUPTED FLAGS: --scope only works with --mode-dump or --mode-stat.\n💡 Run: python main.py --help to see all flags.{RESET}")
        sys.exit(0)
    return name, rest


# pick_scope: finds folders named exactly name under source, returns the one chosen. Exits on no match. Calls: dumper.find_scope_folders, input.
def pick_scope(source, name):
    matches = dumper.find_scope_folders(source, name)
    if not matches:
        print("no match")
        sys.exit(0)
    if len(matches) == 1:
        return matches[0]
    print(f"\n🔎 {len(matches)} folders named '{name}'. Pick one:")
    for n, m in enumerate(matches, 1):
        print(f"  {n}. {m}")
    while True:
        val = input("> ").strip()
        if val.isdigit() and 1 <= int(val) <= len(matches):
            return matches[int(val) - 1]
        print("  ⚠️  Enter a number from the list.")


# run_dump: asks the project folder, checks the root flag, returns the dump text. Calls: ask, expand_home, dumper.
def run_dump(username, scope):
    if HISTORY["use"]:
        rec = get_history("dump")
        source = rec.get("project")
        target = rec.get("target")
        if not source or not target or not os.path.isdir(target):
            print(f"{RED}⚠️  no history for this mode (dump). The saved folder is gone.{RESET}")
            sys.exit(0)
    else:
        source = os.path.normpath(expand_home(ask("\n📂 Enter the PROJECT folder to dump:\n> "), username))
        if not os.path.isdir(source):
            print("folder not exist")
            sys.exit(0)
    if not dumper.find_root_flag(source):
        print("no root flag found")
        sys.exit(0)
    if not HISTORY["use"]:
        target = pick_scope(source, scope) if scope else source
    HISTORY["pending"]["dump"] = {"project": source, "target": target}
    bad = dumper.check_flags(target)
    if bad:
        print(f"{RED}❌  CORRUPTED FLAG: {bad}\n💡 Run: python main.py --help to see all flags.{RESET}")
        sys.exit(0)
    with busy("dump"):
        return dumper.dump_directory(target)


# parse_stat_args: reads the --mode-stat flags, returns (info, report, item) with None when missing, and exits red on any misuse. Calls: none.
def parse_stat_args(argv):
    choices = {"info": None, "report": None, "item": None}
    allowed = {"info": ("full", "size", "child"), "report": ("live", "disk"), "item": ("file", "folder")}
    for arg in argv:
        if arg == "--mode-stat":
            continue
        kind = next((k for k in allowed if arg.startswith(f"--{k}-")), None)
        if kind is None or arg[len(f"--{kind}-"):] not in allowed[kind] or choices[kind] is not None:
            print(f"{RED}❌  CORRUPTED FLAGS: {arg} is not allowed with --mode-stat. Fix or remove it.\n💡 Run: python main.py --help to see all flags.{RESET}")
            sys.exit(0)
        choices[kind] = arg[len(f"--{kind}-"):]
    return choices["info"], choices["report"] or "live", choices["item"]


# run_stat: runs --mode-stat alone, checks the flags, then prints the scoped tree or saves it to a full path. Calls: parse_stat_args, get_username, expand_home, ask, resolve_output_path, dumper.find_root_flag, dumper.check_flags, statreport.build_tree_text.
def run_stat(argv, scope):
    info, report, item = parse_stat_args(argv)
    username = get_username()
    if HISTORY["use"]:
        rec = get_history("stat")
        source = rec.get("project")
        target = rec.get("target")
        if not source or not target or not os.path.isdir(target):
            print(f"{RED}⚠️  no history for this mode (stat). The saved folder is gone.{RESET}")
            sys.exit(0)
    else:
        source = os.path.normpath(expand_home(ask("\n📂 Enter the PROJECT folder to stat:\n> "), username))
        if not os.path.isdir(source):
            print("folder not exist")
            sys.exit(0)
    if not dumper.find_root_flag(source):
        print("no root flag found")
        sys.exit(0)
    if not HISTORY["use"]:
        target = pick_scope(source, scope) if scope else source
    HISTORY["pending"]["stat"] = {"project": source, "target": target, "disk": None}
    bad = dumper.check_flags(target)
    if bad:
        print(f"{RED}❌  CORRUPTED FLAG: {bad}\n💡 Run: python main.py --help to see all flags.{RESET}")
        sys.exit(0)
    with busy("stat"):
        text = statreport.build_tree_with_spinner(target, info, item)
    if report == "disk":
        if HISTORY["use"]:
            saved = get_history("stat").get("disk")
            if not saved:
                print(f"{RED}⚠️  no history for this mode (stat).{RESET}")
                sys.exit(0)
            target = os.path.normpath(saved)
        else:
            target = os.path.normpath(expand_home(ask("\n📄 Enter the FULL FILE PATH to save the report:\n> "), username))
        folder = os.path.dirname(target)
        if not os.path.isdir(folder):
            print("path didnt exist")
            sys.exit(0)
        path = resolve_output_path(folder, os.path.basename(target))
        with busy("saving"):
            register_file(path)
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
        HISTORY["pending"]["stat"]["disk"] = path
        print(f"✅  Done! Saved to: {path}")
    else:
        print(text)


# print_help: prints every flag and what it does. Calls: none.
def print_help():
    print("""
PYTHON MAIN: python main.py [flags]

MODES (pick one, or combine with commas; order is always dump -> extract -> split)
  --mode-dump                 dump the project folder (asks for project folder)
  --mode-extract              extract comments (asks for input file if dump is not used)
  --mode-split                split the output into parts (asks for input file if dump/extract not used)
  --mode-dump,extract,split   example of combining modes

MODE OPTIONS
  --dumptype-name             dump file names only (needs dump)
  --dumptype-content          dump file contents only (needs dump)
  --extractype-header         keep only the header comments (needs extract)
  --extractype-body           keep everything except the header comments (needs extract)
  --chunk-N                   split size in KB, e.g. --chunk-100 (needs split, asked if missing)

STAT (single mode only, cannot be mixed with other modes)
  --mode-stat                 quick tree of the in-scope files and folders
  --info-full                 show both size and child count
  --info-size                 show sizes only
  --info-child                show child counts only
  --report-live               print the tree to the terminal (default)
  --report-disk               ask for a full file path and save the tree there
  --item-file                 show files only
  --item-folder               show folders only

SCOPE (with --mode-dump or --mode-stat only)
  --scope "<name>"            start from the one folder with this exact name

OTHER
  --path-history              use the saved paths in History.txt and ask nothing (overwrites outputs)
  --version                   show the version number (must be used alone)
  --help                      show this help (must be used alone)
""")


# main: runs the chosen modes in order and saves the final output. Calls: parse_args, get_username, run_dump, read_input, extractor, ask_chunk, splitter, resolve_split_base, resolve_output_path.
# main: installs the signal handlers, runs the app, and cleans up on a confirmed stop. Calls: run_app, clean_partial_files.
def main():
    signal.signal(signal.SIGINT, on_signal)
    signal.signal(signal.SIGTERM, on_signal)
    try:
        run_app()
        save_pending()
    except StopRequested:
        ACTIVE["phase"] = None
        clean_partial_files()
        print("⛔ Stopped by user. Partial files removed, memory released.")
        sys.exit(0)


# run_app: the real program flow, unchanged, now run under main(). Calls: parse_args, get_username, run_dump, run_stat.
def run_app():
    print("=" * 50)
    print("   MAIN")
    print("=" * 50)

    if "--help" in sys.argv[1:]:
        if len(sys.argv) != 2:
            print(f"{RED}❌  CORRUPTED FLAGS: --help must be used alone. Remove the other flags.{RESET}")
            sys.exit(0)
        print_help()
        return

    if "--version" in sys.argv[1:]:
        if len(sys.argv) != 2:
            print(f"{RED}❌  CORRUPTED FLAGS: --version must be used alone. Remove the other flags.\n💡 Run: python main.py --help to see all flags.{RESET}")
            sys.exit(0)
        print(f"python main.py version {VERSION}")
        return

    HISTORY["use"] = "--path-history" in sys.argv[1:]
    scope, rest = take_scope([a for a in sys.argv[1:] if a != "--path-history"])
    if HISTORY["use"] and scope:
        print(f"{RED}❌  CORRUPTED FLAGS: --path-history cannot be used with --scope.\n💡 Run: python main.py --help to see all flags.{RESET}")
        sys.exit(0)

    if "--mode-stat" in rest:
        run_stat(rest, scope)
        return

    modes, chunk_kb, extractype, dumptype = parse_args(rest)
    check_history_modes(modes)
    username = get_username()
    downloads = os.path.join("/home", username, "Downloads")

    if "dump" in modes:
        text = run_dump(username, scope)
        if dumptype:
            text = dumper.filter_dump(text, dumptype)
    else:
        text = read_input(username, modes)

    if "extract" in modes:
        HISTORY["pending"]["extract"] = {"input": HISTORY["input_path"]}
        with busy("extract"):
            if extractype:
                text = extractor.run_part_extraction(text, extractype)
            else:
                text = extractor.run_extraction(text)

    if "split" in modes:
        if HISTORY["use"]:
            rec = get_history("split")
            if chunk_kb is None:
                chunk_kb = rec.get("chunk")
            folder = rec.get("folder")
            if not chunk_kb or not folder or not os.path.isdir(folder):
                print(f"{RED}⚠️  no history for this mode (split).{RESET}")
                sys.exit(0)
        else:
            if chunk_kb is None:
                chunk_kb = ask_chunk()
            folder = os.path.normpath(expand_home(
                ask(f"\n📁 Enter the DESTINATION FOLDER (Enter = {downloads}):\n> ", default=downloads),
                username,
            ))
            if not os.path.isdir(folder):
                print("path didnt exist")
                sys.exit(0)
        base = resolve_split_base(folder, "split")
        HISTORY["pending"]["split"] = {
            "input": HISTORY["input_path"] if "extract" not in modes else None,
            "folder": folder,
            "chunk": chunk_kb,
        }
        with busy("split"):
            parts = splitter.split_text(text, chunk_kb, base)
            for n, part in enumerate(parts, 1):
                path = os.path.join(folder, f"{base}_part{n}.txt")
                register_file(path)
                with open(path, "w", encoding="utf-8") as f:
                    f.write(part)
                print(f"  📄 {path}")
        print(f"✅  Done! {len(parts)} part(s) saved.")
    else:
        last = modes[-1]
        if HISTORY["use"]:
            path = get_history(last).get("output")
            if not path:
                print(f"{RED}⚠️  no history for this mode ({last}).{RESET}")
                sys.exit(0)
        else:
            name = ask(f"\n📄 Enter the FINAL FILE NAME (Enter = {last}.txt):\n> ", default=f"{last}.txt")
            if not name.endswith(".txt"):
                name += ".txt"
            os.makedirs(downloads, exist_ok=True)
            path = resolve_output_path(downloads, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with busy("saving"):
            register_file(path)
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
        HISTORY["pending"][last]["output"] = path
        print(f"✅  Done! Saved to: {path}")


if __name__ == "__main__":
    main()