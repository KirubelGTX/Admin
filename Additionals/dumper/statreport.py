# statreport.py: builds the quick stat tree for --mode-stat.
# Scope comes from dumper.py (same local rules as the dump), so stat and dump never disagree.
# A folder is listed unless both its rules are disable. A file is listed if its name rule matches.
# build_tree_text returns plain text; main.py decides whether it goes to the terminal or to a file.
import os
import sys
import threading
import time

import dumper


# ancestors_or_self: returns the folder path, then each parent up to source_path. Calls: none.
def ancestors_or_self(path, source_path):
    chain = []
    cur = path
    while True:
        chain.append(cur)
        if cur == source_path:
            break
        parent = os.path.dirname(cur)
        if parent == cur:
            break
        cur = parent
    return chain


# collect_scope: walks the tree and returns each listed folder with its listed files, in walk order. Calls: dumper.resolve_folder_rules, dumper.rule_matches.
def collect_scope(source_path):
    effective = {}
    folders = []
    for root, dirs, files in os.walk(source_path):
        dirs.sort()
        folder_path = os.path.normpath(root)
        parent_path = os.path.normpath(os.path.dirname(folder_path))
        rules = dumper.resolve_folder_rules(files, effective.get(parent_path, (dumper.NO_RULE, dumper.NO_RULE)))
        effective[folder_path] = rules
        name_rule, content_rule = rules
        if name_rule[0] == "disable" and content_rule[0] == "disable":
            continue
        listed = []
        for filename in sorted(files):
            if filename.startswith(dumper.MARKER_PREFIX):
                continue
            ext = os.path.splitext(filename)[1].lower()
            if dumper.rule_matches(name_rule, ext):
                listed.append((filename, os.path.getsize(os.path.join(root, filename))))
        folders.append((folder_path, listed))
    return folders


# compute_totals: adds size, file count and folder count into every folder and its ancestors. Calls: ancestors_or_self.
def compute_totals(folders, source_path):
    totals = {}
    for folder_path, listed in folders:
        own_size = sum(size for _, size in listed)
        for a in ancestors_or_self(folder_path, source_path):
            t = totals.setdefault(a, {"size": 0, "files": 0, "folders": 0})
            t["size"] += own_size
            t["files"] += len(listed)
            if a != folder_path:
                t["folders"] += 1
    return totals


# file_info: returns the size suffix for a file when info is size or full. Calls: none.
def file_info(size, info):
    if info in ("full", "size"):
        return f"  [{size:,} bytes]"
    return ""


# folder_info: returns the size and child-count suffix for a folder based on info. Calls: none.
def folder_info(t, info):
    parts = []
    if info in ("full", "size"):
        parts.append(f"{t['size']:,} bytes")
    if info in ("full", "child"):
        parts.append(f"{t['files']} files, {t['folders']} folders")
    return f"  [{', '.join(parts)}]" if parts else ""


# build_tree_text: returns the scoped tree as text. info is full, size, child or None; item is file, folder or None (both). Calls: collect_scope, compute_totals, file_info, folder_info.
def build_tree_text(source_path, info, item):
    source_path = os.path.normpath(source_path)
    folders = collect_scope(source_path)
    totals = compute_totals(folders, source_path)
    lines = []
    for folder_path, listed in folders:
        rel = os.path.relpath(folder_path, source_path)
        depth = 0 if rel == "." else rel.count(os.sep) + 1
        indent = "  " * depth
        if item != "file":
            name = os.path.basename(folder_path) or folder_path
            lines.append(f"{indent}{name}/{folder_info(totals[folder_path], info)}")
        if item != "folder":
            for filename, size in listed:
                if item == "file":
                    shown = os.path.relpath(os.path.join(folder_path, filename), source_path)
                    lines.append(f"{shown}{file_info(size, info)}")
                else:
                    lines.append(f"{indent}  {filename}{file_info(size, info)}")
    if not lines:
        return "(nothing in scope)\n"
    return "\n".join(lines) + "\n"


# build_tree_with_spinner: runs build_tree_text while a spinner moves on stderr so the user sees it is working. Calls: build_tree_text.
def build_tree_with_spinner(source_path, info, item):
    done = threading.Event()

    def spin():
        frames = "|/-\\"
        i = 0
        while not done.is_set():
            sys.stderr.write(f"\r  scanning project {frames[i % len(frames)]} ")
            sys.stderr.flush()
            i += 1
            time.sleep(0.1)
        sys.stderr.write("\r" + " " * 30 + "\r")
        sys.stderr.flush()

    worker = threading.Thread(target=spin, daemon=True)
    worker.start()
    try:
        return build_tree_text(source_path, info, item)
    finally:
        done.set()
        worker.join()


# build_tree_with_spinner: runs build_tree_text while a spinner moves on stderr so the user sees it is working. Calls: build_tree_text.
def build_tree_with_spinner(source_path, info, item):
    done = threading.Event()

    def spin():
        frames = "|/-\\"
        i = 0
        while not done.is_set():
            sys.stderr.write(f"\r  scanning project {frames[i % len(frames)]} ")
            sys.stderr.flush()
            i += 1
            time.sleep(0.1)
        sys.stderr.write("\r" + " " * 30 + "\r")
        sys.stderr.flush()

    worker = threading.Thread(target=spin, daemon=True)
    worker.start()
    try:
        return build_tree_text(source_path, info, item)
    finally:
        done.set()
        worker.join()