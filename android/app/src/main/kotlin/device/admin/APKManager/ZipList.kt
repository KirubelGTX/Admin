// ZipList.kt — lists one folder through the file manager daemon.
// Parses "[a.folder,b.file]", keeps folders and .zip files, folders first.
// Posts the result on the main thread. Used by ZipPickerDialog.kt.

package device.admin

import android.os.Handler
import android.os.Looper

object ZipList {
    // function:load — asks FileManagerBridge for a folder and posts (name, isFolder) pairs to main. calls: FileManagerBridge.request, parse.
    fun load(path: String, onResult: (List<Pair<String, Boolean>>) -> Unit) {
        val main = Handler(Looper.getMainLooper())
        FileManagerBridge.request(path) { text -> main.post { onResult(parse(text)) } }
    }

    // function:parse — turns "[a.folder,b.file]" into (name, isFolder) pairs, folders and .zip files only. calls: split, lastIndexOf.
    private fun parse(text: String): List<Pair<String, Boolean>> {
        val body = text.trim().removePrefix("[").removeSuffix("]")
        if (body.isEmpty()) return emptyList()
        return body.split(",").mapNotNull { item ->
            val dot = item.lastIndexOf('.')
            if (dot < 0) return@mapNotNull null
            val name = item.substring(0, dot)
            when (item.substring(dot + 1)) {
                "folder", "sym_folder" -> Pair(name, true)
                "file", "sym_file" -> if (name.endsWith(".zip")) Pair(name, false) else null
                else -> null
            }
        }.sortedWith(compareBy({ !it.second }, { it.first.lowercase() }))
    }
}