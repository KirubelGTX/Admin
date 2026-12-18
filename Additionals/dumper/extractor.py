import io
import os
import re


# ---------------------------------------------------------------------------
# Comment extraction — same solid logic from original, untouched
# ---------------------------------------------------------------------------

C_STYLE_EXTS = {
    ".dart", ".kt", ".kts", ".c", ".h", ".cc", ".cpp", ".hpp", ".cxx",
    ".java", ".js", ".ts", ".gradle", ".swift", ".m", ".mm",
}
HASH_STYLE_EXTS = {".py", ".sh", ".yaml", ".yml", ".toml", ".cfg", ".ini"}
XML_STYLE_EXTS  = {".xml", ".html", ".htm"}
CMAKE_EXTS      = {".cmake"}
CMAKE_NAMES     = {"cmakelists.txt"}


def extract_c_style(content):
    comments = []
    i = 0
    n = len(content)
    in_string = None

    while i < n:
        ch = content[i]
        if in_string:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == in_string:
                in_string = None
            i += 1
            continue
        if ch in ('"', "'"):
            in_string = ch
            i += 1
            continue
        if ch == "/" and i + 1 < n and content[i + 1] == "/":
            end = content.find("\n", i)
            end = end if end != -1 else n
            comments.append(content[i:end].rstrip())
            i = end
            continue
        if ch == "/" and i + 1 < n and content[i + 1] == "*":
            end = content.find("*/", i + 2)
            end = end + 2 if end != -1 else n
            comments.append(content[i:end].strip())
            i = end
            continue
        i += 1
    return comments


def extract_hash_style(content):
    comments = []
    i = 0
    n = len(content)
    in_string = None

    while i < n:
        ch = content[i]
        if in_string:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == in_string:
                in_string = None
            i += 1
            continue
        if ch in ('"', "'"):
            in_string = ch
            i += 1
            continue
        if ch == "#":
            end = content.find("\n", i)
            end = end if end != -1 else n
            comments.append(content[i:end].rstrip())
            i = end
            continue
        i += 1
    return comments


def extract_xml_style(content):
    return [m.group(0).strip() for m in re.finditer(r"<!--.*?-->", content, re.DOTALL)]


def extract_cmake_style(content):
    comments = []
    for m in re.finditer(r"#\[(=*)\[.*?\]\1\]", content, re.DOTALL):
        comments.append(m.group(0).strip())
        content = content.replace(m.group(0), "")
    comments.extend(extract_hash_style(content))
    return comments


def extract_python_docstrings(content):
    return [m.group(0).strip() for m in re.finditer(r'("""|\'\'\')(.*?)\1', content, re.DOTALL)]


def extract_comments(filename, content):
    ext       = os.path.splitext(filename)[1].lower()
    lower_name = filename.lower()
    if lower_name in CMAKE_NAMES or ext in CMAKE_EXTS:
        return extract_cmake_style(content)
    if ext in C_STYLE_EXTS:
        return extract_c_style(content)
    if ext in HASH_STYLE_EXTS:
        found = extract_hash_style(content)
        if ext == ".py":
            found += extract_python_docstrings(content)
        return found
    if ext in XML_STYLE_EXTS:
        return extract_xml_style(content)
    return []


# ---------------------------------------------------------------------------
# Dump parsing — same reliable parser from original
# ---------------------------------------------------------------------------

FILE_SEP = "-" * 80

def strip_size_suffix(header):
    return re.sub(r"\s*\[[\d,]+ bytes\]\s*$", "", header).strip()


def parse_dump(text):
    lines = text.split("\n")
    i = 0
    n = len(lines)
    entries = []

    while i < n:
        line = lines[i]

        if line.startswith("FOLDER:"):
            entries.append(("folder", strip_size_suffix(line[len("FOLDER:"):].strip())))
            i += 1
            continue

        if line.startswith("FILE:"):
            header = strip_size_suffix(line[len("FILE:"):].strip())
            i += 1
            # skip ~~~~ separator
            if i < n and set(lines[i].strip()) <= {"~"} and lines[i].strip():
                i += 1
            content_lines = []
            while i < n and not lines[i].startswith(FILE_SEP):
                content_lines.append(lines[i])
                i += 1
            content = "\n".join(content_lines)
            entries.append(("file", header, content))
            i += 1
            continue

        i += 1

    return entries


# ---------------------------------------------------------------------------
# Tree builder
# ---------------------------------------------------------------------------

def build_tree(entries):
    """
    Returns:
      - tree_lines : list of display strings (the index section)
      - id_to_file : dict  { "i1": full_file_path }
      - file_to_id : dict  { full_file_path: "i1" }   (only files WITH comments)
      - file_comments: dict { full_file_path: [comment, ...] }
    """
    # First pass — collect comments per file
    file_comments = {}
    for entry in entries:
        if entry[0] == "file":
            _, fpath, content = entry
            fname    = os.path.basename(fpath)
            comments = extract_comments(fname, content)
            file_comments[fpath] = comments

    # Build nested dict tree  { folder_path: [file_paths...] }
    # Keep insertion order so tree matches original walk order
    folder_files = {}   # folder_path -> list of file_paths in order
    folder_order = []   # folder paths in encounter order
    current_folder = None

    for entry in entries:
        if entry[0] == "folder":
            current_folder = entry[1]
            if current_folder not in folder_files:
                folder_files[current_folder] = []
                folder_order.append(current_folder)
        elif entry[0] == "file":
            fpath = entry[1]
            if current_folder is not None:
                folder_files[current_folder].append(fpath)

    # Find the common root prefix to strip for display
    all_paths = [f for files in folder_files.values() for f in files] + folder_order
    if all_paths:
        # Find common prefix folder
        root = os.path.commonpath(all_paths) if len(all_paths) > 1 else os.path.dirname(all_paths[0])
    else:
        root = ""

    def rel(path):
        try:
            r = os.path.relpath(path, root)
            return r
        except ValueError:
            return path   # different drive on Windows — keep full path

    # Assign IDs only to files that have comments
    id_to_file = {}
    file_to_id = {}
    counter    = 1
    for folder in folder_order:
        for fpath in folder_files[folder]:
            if file_comments.get(fpath):
                fid             = f"i{counter}"
                id_to_file[fid] = fpath
                file_to_id[fpath] = fid
                counter += 1

    # Build display tree lines
    tree_lines = []
    tree_lines.append(f"{root}\\")

    prev_parts = []
    for folder in folder_order:
        rel_folder = rel(folder)
        parts      = rel_folder.replace("\\", "/").split("/")
        # skip "." (root itself)
        if parts == ["."]:
            parts = []

        # figure out indent depth
        depth = len(parts)

        if parts:
            # print folder name with indent
            indent = "  " * depth
            tree_lines.append(f"{indent}{parts[-1]}/")

        for fpath in folder_files[folder]:
            fname   = os.path.basename(fpath)
            fid     = file_to_id.get(fpath)
            findent = "  " * (depth + 1)
            if fid:
                # show  filename - id.ext  e.g.  main.dart - i3.dart
                ext  = os.path.splitext(fname)[1]
                tree_lines.append(f"{findent}{fname}  - {fid}{ext}")
            else:
                tree_lines.append(f"{findent}{fname}  [no comment]")

        prev_parts = parts

    return tree_lines, id_to_file, file_to_id, file_comments


# ---------------------------------------------------------------------------
# Main extraction driver — new compact format
# ---------------------------------------------------------------------------

def run_extraction(dump_text):
    entries = parse_dump(dump_text)
    tree_lines, id_to_file, file_to_id, file_comments = build_tree(entries)

    total_files_with_comments = len(id_to_file)
    total_comments = sum(len(v) for v in file_comments.values())
    total_files    = sum(1 for e in entries if e[0] == "file")
    total_folders  = sum(1 for e in entries if e[0] == "folder")

    with io.StringIO() as out:
        out.write("COMMENT EXTRACT\n\n")

        # Tree / index section
        out.write("INDEX\n")
        for line in tree_lines:
            out.write(line + "\n")
        out.write("\n")

        # Comment blocks — compact
        out.write("COMMENTS\n\n")
        for fid, fpath in id_to_file.items():
            comments = file_comments[fpath]
            out.write(f"{fid}:\n")
            out.write("\n".join(comments))
            out.write("\n/max/\n\n")

        # Summary
        out.write("SUMMARY\n")
        out.write(f"  Folders : {total_folders}\n")
        out.write(f"  Files   : {total_files}\n")
        out.write(f"  With comments : {total_files_with_comments}\n")
        out.write(f"  Comments: {total_comments}\n")
        return out.getvalue()


# comment_prefixes_for: returns the line-start markers that count as comments for this file type. Calls: none.
def comment_prefixes_for(filename):
    ext = os.path.splitext(filename)[1].lower()
    if filename.lower() in CMAKE_NAMES or ext in CMAKE_EXTS:
        return ("#",)
    if ext in C_STYLE_EXTS:
        return ("//", "/*", "*")
    if ext in HASH_STYLE_EXTS:
        return ("#",)
    if ext in XML_STYLE_EXTS:
        return ("<!--",)
    return ()


# split_header_body: finds the first comment-only line, takes the comment block from it, returns (header_lines, body_lines). Calls: comment_prefixes_for.
def split_header_body(filename, content):
    prefixes = comment_prefixes_for(filename)
    lines = content.split("\n")
    start = next((i for i, line in enumerate(lines) if line.strip().startswith(prefixes)), None)
    if start is None:
        return [], lines
    end = start
    while end < len(lines) and lines[end].strip().startswith(prefixes):
        end += 1
    return lines[start:end], lines[:start] + lines[end:]


# run_part_extraction: builds header-only or body-only text for every file in the dump. Calls: parse_dump, split_header_body.
def run_part_extraction(dump_text, which):
    entries = parse_dump(dump_text)
    with io.StringIO() as out:
        out.write(f"EXTRACT {which.upper()}\n\n")
        for entry in entries:
            if entry[0] != "file":
                continue
            _, fpath, content = entry
            header, body = split_header_body(os.path.basename(fpath), content)
            chosen = header if which == "header" else body
            if not any(line.strip() for line in chosen):
                continue
            out.write(f"FILE: {fpath}\n")
            out.write("\n".join(chosen))
            out.write("\n/max/\n\n")
        return out.getvalue()



