// ApplyMeta.cc: sets owner, group, permissions and selinux context from the manifest.
// * in owner and group becomes the app name, context * becomes the cut arg2.
// Goes from the last line to the first so folders are done after their content.

#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include "ApplyMeta.h"
#include "NameMap.h"

// DestPath: turns manifest entry a/b into /a/b, empty if no name; calls nothing
static std::string DestPath(const std::string& entry) {
    if (entry.empty()) return "";
    return "/" + entry;
}

// CutContext: drops the first 3 fields of the context and keeps the rest (s0:c228,...); calls find
bool CutContext(const std::string& context, std::string& cut) {
    size_t p = 0;
    for (int k = 0; k < 3; k++) {
        p = context.find(':', p);
        if (p == std::string::npos) {
            printf("bad context: %s\n", context.c_str());
            return false;
        }
        p++;
    }
    cut = context.substr(p);
    if (cut.empty()) {
        printf("bad context: %s\n", context.c_str());
        return false;
    }
    return true;
}

// ApplyMeta: sets owner, group, mode and context on every manifest entry; calls DestPath, ToUid, ToGid, lchown, chmod, lsetxattr
bool ApplyMeta(const std::vector<ManifestLine>& lines, const std::string& appName, const std::string& cut) {
    bool ok = true;
    for (size_t i = lines.size(); i-- > 0;) {
        const ManifestLine& m = lines[i];
        std::string path = DestPath(m.entry);
        if (path.empty()) continue;
        uid_t uid;
        gid_t gid;
        if (!ToUid(m.owner, appName, uid) || !ToGid(m.group, appName, gid)) {
            ok = false;
            continue;
        }
        if (lchown(path.c_str(), uid, gid) != 0) {
            printf("cannot chown: %s\n", path.c_str());
            ok = false;
        }
        struct stat st;
        if (lstat(path.c_str(), &st) == 0 && !S_ISLNK(st.st_mode) && chmod(path.c_str(), m.mode) != 0) {
            printf("cannot chmod: %s\n", path.c_str());
            ok = false;
        }
        if (m.ctx.size() >= 2 && m.ctx.compare(m.ctx.size() - 2, 2, ":*") == 0) {
            std::string ctx = m.ctx.substr(0, m.ctx.size() - 1) + cut;
            if (lsetxattr(path.c_str(), "security.selinux", ctx.c_str(), ctx.size() + 1, 0) != 0) {
                printf("cannot set context: %s\n", path.c_str());
                ok = false;
            }
        }
    }
    printf("meta done\n");
    return ok;
}