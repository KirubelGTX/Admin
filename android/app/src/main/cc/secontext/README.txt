SecontextReadme
Tool: secontext, prints an app's full SELinux context. Runs on the phone as root.

FILES
main.cc           entry point, reads args and prints the result
ContextBuilder.cc/h builds u:r:DOMAIN:s0:c... from domain, levelFrom, uid
ByteReader.cc/h   reads little-endian numbers from bytes
ZipReader.cc/h    pulls one file out of a zip (base.apk) and unpacks it
ManifestReader.cc/h reads targetSdk from the binary AndroidManifest.xml
PackageReader.cc/h  gets uid, priv flag, cert of a package from packages.xml
SeappRule.cc/h    reads one seapp_contexts line with every key
RuleLoader.cc/h   loads all seapp_contexts files
RuleSorter.cc/h   sorts rules in Android's order
RuleMatcher.cc/h  picks the first rule that fits the app
SeinfoFinder.cc/h turns the signing cert into a seinfo tag
UidName.cc/h      turns uid into a user name
build.sh          compiles all .cc with NDK (level 24, arm64, zlib) into build/secontext

BUILT
- secontext <packageName> <apkPath> prints the context (tower and filemanager matched ps)
- reads uid, priv, cert, targetSdk by itself, then matches all the phone's rules

OBSERVED PROBLEMS (not handled, not tested, may give a wrong answer)
- hidden attribute names in a manifest
- shared-uid apps may need the group's lowest targetSdk
- cloned / work profile copies (main user only)
- 2+ certs or per-package seinfo rules

WORKING PATHS
- PC source: /home/Arch/project/Admin/android/app/src/main/cc/secontext/
- phone tool: /data/admin/secontext
- app list: /data/system/packages.xml
- find APK path: pm path <packageName>

LEFT
- nothing, it does what I want