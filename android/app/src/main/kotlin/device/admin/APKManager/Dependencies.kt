package device.admin

import java.io.File

// Dependencies.kt — per-app dependency map (app -> restricted apps it frees on focus).
// Owns its disk file, RAM map, load, save, migrate, get, add and remove.
// Focus.kt frees deps on focus and re-restricts on blur.
object Dependencies {
    // file — disk path where dependencies persist 💾
    private val file = File("/data/admin/Configurations/Main/dependencies.txt")

    // map — RAM copy: packageName -> set of dependency package names 🐏
    internal val map = mutableMapOf<String, MutableSet<String>>()

    // function:load — reads file into map at init(). calls: File.readLines, LogStore.push.
    internal fun load() {
        if (file.exists()) {
            for (line in file.readLines()) {
                val trimmed = line.trim()
                if (trimmed.isEmpty() || !trimmed.contains(":")) continue
                val pkg = trimmed.substringBefore(":")
                val deps = trimmed.substringAfter(":").split(",").map { it.trim() }.filter { it.isNotEmpty() }.toMutableSet()
                if (deps.isNotEmpty()) map[pkg] = deps
            }
        }
        LogStore.push("APKManager: loaded dependencies (${map.size} apps with deps)")
    }

    // function:save — rewrites the whole file from map. calls: File.writeText.
    internal fun save() {
        file.parentFile?.mkdirs()
        val lines = map.entries.filter { it.value.isNotEmpty() }.map { "${it.key}:${it.value.joinToString(",")}" }
        file.writeText(lines.joinToString("\n") + if (lines.isNotEmpty()) "\n" else "")
    }

    // function:migrateNetworkDeps — one-time merge of old network_deps.txt into map, then deletes it. calls: File.readLines, save, LogStore.push.
    internal fun migrateNetworkDeps() {
        val networkDepsFile = File("/data/admin/Configurations/Main/network_deps.txt")
        if (!networkDepsFile.exists()) return
        try {
            var merged = 0
            for (line in networkDepsFile.readLines()) {
                val trimmed = line.trim()
                if (trimmed.isEmpty() || !trimmed.contains(":")) continue
                val pkg = trimmed.substringBefore(":")
                val deps = trimmed.substringAfter(":").split(",").map { it.trim() }.filter { it.isNotEmpty() }
                if (deps.isEmpty()) continue
                val set = map.getOrPut(pkg) { mutableSetOf() }
                for (d in deps) set.add(d)
                merged++
            }
            save()
            networkDepsFile.delete()
            LogStore.push("APKManager: migrated $merged networkDeps entries into dependencies, deleted network_deps.txt")
        } catch (e: Throwable) {
            LogStore.push("APKManager: networkDeps migration failed: ${e.message}")
        }
    }

    // function:get — returns the dependency package list of an app. calls: nothing.
    fun get(packageName: String): List<String> {
        return map[packageName]?.toList() ?: emptyList()
    }

    // function:add — adds dep to the app's set, saves. calls: save, LogStore.push.
    fun add(packageName: String, depPackageName: String) {
        val set = map.getOrPut(packageName) { mutableSetOf() }
        if (set.add(depPackageName)) {
            save()
            LogStore.push("APKManager: added dependency $depPackageName -> $packageName")
        }
    }

    // function:remove — removes dep from the app's set, saves. calls: save, LogStore.push.
    fun remove(packageName: String, depPackageName: String) {
        map[packageName]?.let { set ->
            if (set.remove(depPackageName)) {
                save()
                LogStore.push("APKManager: removed dependency $depPackageName -> $packageName")
            }
        }
    }
}