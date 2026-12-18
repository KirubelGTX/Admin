import io
import os

FOLDER_SEP  = "=" * 80
FILE_SEP    = "-" * 80
def read_file_content(filepath):
    try:
        with open(filepath, "r", encoding="utf-8") as f:
            return f.read()
    except UnicodeDecodeError:
        pass
    try:
        with open(filepath, "r", encoding="latin-1") as f:
            return f.read()
    except Exception as e:
        return f"[COULD NOT READ FILE — {e}]"

MARKER_PREFIX = "___extractor."

NO_RULE = ("disable", None)  # the rule when nothing applies: disabled, no extensions
VALID_MODES = ("include", "ignore", "disable")


# parse_local_flag: reads a local flag name, returns (name_rule, content_rule) or None if the name is wrong. Calls: none.
def parse_local_flag(filename):
    prefix = MARKER_PREFIX + "local."
    if not filename.startswith(prefix):
        return None
    parts = filename[len(prefix):].split(".")
    if len(parts) != 4:
        return None
    rules = []
    for mode, ext_part in ((parts[0], parts[1]), (parts[2], parts[3])):
        if mode not in VALID_MODES:
            return None
        if mode == "disable":
            if ext_part != "all":
                return None
            rules.append(NO_RULE)
            continue
        exts = {e.strip().lower() for e in ext_part.split("&") if e.strip()}
        if not exts:
            return None
        rules.append((mode, "all" if "all" in exts else {"." + e for e in exts}))
    return rules[0], rules[1]


# rule_matches: returns True if a rule covers a file with this extension. Calls: none.
def rule_matches(rule, ext):
    mode, exts = rule
    if mode == "disable":
        return False
    return exts == "all" or ext in exts


# check_flags: walks the whole tree, returns a message for the first corrupted flag, or None if all are fine. Calls: parse_local_flag.
def check_flags(source_path):
    for root, dirs, files in os.walk(source_path):
        local_count = 0
        for f in files:
            if not f.startswith(MARKER_PREFIX) or f == MARKER_PREFIX + "root":
                continue
            if parse_local_flag(f) is None:
                return os.path.join(root, f)
            local_count += 1
        if local_count > 1:
            return f"{root}  (two local flags in this folder)"
    return None

# find_scope_folders: returns every subfolder under source_path whose name is exactly name, in walk order. Calls: os.walk.
def find_scope_folders(source_path, name):
    matches = []
    source_path = os.path.normpath(source_path)
    for root, dirs, files in os.walk(source_path):
        dirs.sort()
        folder_path = os.path.normpath(root)
        if folder_path == source_path:
            continue
        if os.path.basename(folder_path) == name:
            matches.append(folder_path)
    return matches

def find_root_flag(source_path):
    # find_root_flag: returns True if ___extractor.root sits directly inside source_path, else False. Calls: os.listdir.
    try:
        entries = os.listdir(source_path)
    except Exception:
        return False
    return MARKER_PREFIX + "root" in entries

# resolve_folder_rules: returns (name_rule, content_rule) for a folder from its own local flag, else inherits the parent's include rules. Calls: parse_local_flag.
def resolve_folder_rules(files, parent_rules):
    own = None
    for f in files:
        parsed = parse_local_flag(f)
        if parsed is not None:
            own = parsed
    if own is not None:
        return own
    return tuple(r if r[0] == "include" else NO_RULE for r in parent_rules)

# dump_directory: walks the tree, resolves each folder's name and content rules, returns the dump text. Calls: resolve_folder_rules, rule_matches, read_file_content.
def dump_directory(source_path):
    total_folders = 0
    total_files   = 0
    failed_files  = 0

    source_path = os.path.normpath(source_path)

    print(f"\n📂 Scanning : {source_path}\n")

    with io.StringIO() as out:
        out.write("DIRECTORY DUMP\n")
        out.write(f"Source : {source_path}\n")
        out.write(FOLDER_SEP + "\n\n")

        effective = {}  # folder_path -> (name_rule, content_rule) in effect for that folder

        for root, dirs, files in os.walk(source_path):
            folder_path = os.path.normpath(root)
            parent_path = os.path.normpath(os.path.dirname(folder_path))

            rules = resolve_folder_rules(files, effective.get(parent_path, (NO_RULE, NO_RULE)))
            effective[folder_path] = rules
            name_rule, content_rule = rules

            if name_rule[0] == "disable" and content_rule[0] == "disable":
                # ghost folder: no rule reaches it, so it is skipped completely
                dirs.sort()
                continue

            folder_size = sum(
                os.path.getsize(os.path.join(root, f))
                for f in files
                if os.path.isfile(os.path.join(root, f))
            )
            out.write(FOLDER_SEP + "\n")
            out.write(f"FOLDER: {folder_path}  [{folder_size:,} bytes]\n")
            out.write(FOLDER_SEP + "\n\n")
            total_folders += 1
            print(f"  📁  {folder_path}  ({folder_size:,} bytes)")

            for filename in sorted(files):
                if filename.startswith(MARKER_PREFIX):
                    continue  # flag files are stripped from the dump
                filepath = os.path.normpath(os.path.join(root, filename))
                ext = os.path.splitext(filename)[1].lower()
                name_ok = rule_matches(name_rule, ext)
                content_ok = rule_matches(content_rule, ext)
                if not (name_ok or content_ok):
                    continue

                file_size = os.path.getsize(filepath)
                out.write(FILE_SEP + "\n")
                out.write(f"FILE: {filepath}  [{file_size:,} bytes]\n")
                out.write("~" * 40 + "\n")

                try:
                    if content_ok:
                        content = read_file_content(filepath)
                    else:
                        content = "[NOT IN EXTRACTOR SCOPE — content skipped]"
                    out.write(content)
                    if content and not content.endswith("\n"):
                        out.write("\n")
                    total_files += 1
                    print(f"      📄  {filename}")
                except Exception as e:
                    out.write(f"[ERROR READING FILE — {e}]\n")
                    failed_files += 1
                    print(f"      ❌  {filename}  ({e})")

                out.write(FILE_SEP + "\n\n")

            dirs.sort()

        out.write("\n" + FOLDER_SEP + "\n")
        out.write("SUMMARY\n")
        out.write(f"  Total folders : {total_folders}\n")
        out.write(f"  Total files   : {total_files}\n")
        if failed_files:
            out.write(f"  Failed reads  : {failed_files}\n")
        out.write(FOLDER_SEP + "\n")
        return out.getvalue()


# filter_dump: keeps only file names ("name") or only file contents ("content") of a finished dump. Calls: none.
def filter_dump(text, dumptype):
    lines = text.split("\n")
    out = []
    i = 0
    while i < len(lines):
        line = lines[i]
        if not line.startswith("FILE:"):
            out.append(line)
            i += 1
            continue
        i += 1
        if i < len(lines) and lines[i] == "~" * 40:
            i += 1
        content_lines = []
        while i < len(lines) and not lines[i].startswith(FILE_SEP):
            content_lines.append(lines[i])
            i += 1
        if dumptype == "name":
            out.append(line)
        elif content_lines != ["[NOT IN EXTRACTOR SCOPE — content skipped]"]:
            out.extend(content_lines)
    return "\n".join(out)



