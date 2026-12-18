import os
PART_MARK = "=== SPLIT PART {n} — original: {name} ==="





def split_text(text, chunk_kb, name):
    # split_text: cuts text into parts of about chunk_kb KB, each starting with its PART_MARK line. Calls: none.
    chunk_bytes = chunk_kb * 1024
    parts = []
    part_num = 1
    buf = [PART_MARK.format(n=part_num, name=name) + "\n"]
    size = len(buf[0].encode("utf-8"))
    for line in text.splitlines(keepends=True):
        line_size = len(line.encode("utf-8"))
        if size + line_size > chunk_bytes and len(buf) > 1:
            parts.append("".join(buf))
            part_num += 1
            buf = [PART_MARK.format(n=part_num, name=name) + "\n"]
            size = len(buf[0].encode("utf-8"))
        buf.append(line)
        size += line_size
    parts.append("".join(buf))
    return parts



