plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

// --- auto-convert admin.pk8 + admin.x509.pem into admin.keystore before build ---
val keysDir       = file("src/main/keys")
val pk8File       = File(keysDir, "admin.pk8")
val pemFile       = File(keysDir, "admin.x509.pem")
val privPemFile   = File(keysDir, "admin.priv.pem")
val pk12File      = File(keysDir, "admin.pk12")
val keystoreFile  = File(keysDir, "admin.keystore")
val keystorePass  = "android"

val buildAdminKeystore by tasks.registering {
    group = "build"
    description = "Convert admin.pk8 + admin.x509.pem into admin.keystore"

    inputs.file(pk8File)
    inputs.file(pemFile)
    outputs.file(keystoreFile)
    outputs.upToDateWhen { false }

    doLast {
        // always regenerate — delete stale intermediates first
        listOf(privPemFile, pk12File, keystoreFile,
               File(keysDir, "admin.der"),
               File(keysDir, "admin.cert.pem")).forEach { if (it.exists()) it.delete() }

        fun run(vararg cmd: String) {
            val p = ProcessBuilder(*cmd).inheritIO().start()
            val code = p.waitFor()
            if (code != 0) throw GradleException("command failed (exit $code): ${cmd.joinToString(" ")}")
        }

        run("openssl", "pkcs8", "-in", pk8File.absolutePath,
            "-inform", "DER", "-outform", "PEM",
            "-out", privPemFile.absolutePath, "-nocrypt")

        // strip PEM armor from cert, decode base64 to raw DER via bash
        val derFile = File(keysDir, "admin.der")
        val certPemFile = File(keysDir, "admin.cert.pem")
        run("bash", "-c",
            "grep -v -- '-----' '${pemFile.absolutePath}' | tr -d '\\n\\r\\t ' | base64 -d > '${derFile.absolutePath}'")

        // rebuild a clean PEM from DER
        run("openssl", "x509", "-inform", "DER",
            "-in", derFile.absolutePath,
            "-out", certPemFile.absolutePath)

        run("openssl", "pkcs12", "-export",
            "-in", certPemFile.absolutePath,
            "-inkey", privPemFile.absolutePath,
            "-out", pk12File.absolutePath,
            "-name", "admin",
            "-passout", "pass:$keystorePass")

        run("keytool", "-importkeystore",
            "-destkeystore", keystoreFile.absolutePath,
            "-srckeystore", pk12File.absolutePath,
            "-srcstoretype", "PKCS12",
            "-srcstorepass", keystorePass,
            "-alias", "admin",
            "-deststorepass", keystorePass,
            "-noprompt")
        logger.lifecycle("admin.keystore created at ${keystoreFile.absolutePath}")
    }
}

tasks.named("preBuild").configure { dependsOn(buildAdminKeystore) }

android {
    namespace = "device.admin"
    compileSdk = 35
    ndkVersion = "26.1.10909125"

    externalNativeBuild {
        cmake {
            path("CMakeLists.txt")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }



    defaultConfig {
        applicationId = "device.admin"
        ndk {
            abiFilters.clear()
            abiFilters.add("arm64-v8a")
        }
        minSdk = 29
        targetSdk = 35
        versionCode = 1
        versionName = "1.0"
    }

    signingConfigs {
        create("release") {
            storeFile = keystoreFile
            storePassword = keystorePass
            keyAlias = "admin"
            keyPassword = keystorePass
        }
    }

    buildFeatures {
        aidl = true
        compose = true
    }

    sourceSets {
        getByName("main") {
            aidl.srcDirs("src/main/aidl")
        kotlin.srcDirs("src/main/kotlin")
        }
    }

    androidResources {
        noCompress += "mp3"
    }

    packaging {
        jniLibs {
            excludes += "**/clipmanager.so"
            excludes += "**/libAlarmSocket.so"
            excludes += "**/libAuthenticator.so"
            excludes += "**/libAvalancheEngine.so"
            excludes += "**/libDaemonSocketManager.so"
            excludes += "**/libFileManagerSocket.so"
            excludes += "**/Encoder.so"
            excludes += "**/libUIMDStream.so"
            excludes += "**/libGlassSnap.so"
            excludes += "**/libGestureEngine.so"
            excludes += "**/libFontEngine.so"
            excludes += "**/libPatternScreen.so"
            excludes += "**/libFocusTracker.so"
            excludes += "**/libIconManager.so"
            excludes += "**/libNotificationManager.so"
            excludes += "**/libReminderSocket.so"
            excludes += "**/libShell.so"
            excludes += "**/libSocketManager.so"
            excludes += "**/libSoundEngine.so"
            excludes += "**/libTouchSocket.so"
        }
    }

    buildTypes {
        release {
            // Use the custom admin keystore
            signingConfig = signingConfigs.getByName("release")
            isMinifyEnabled = false
            isShrinkResources = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }
}

tasks.withType<org.jetbrains.kotlin.gradle.tasks.KotlinCompile>().configureEach {
    compilerOptions {
        jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17)
    }
}

repositories {
    google()
    mavenCentral()
    maven { url = uri("https://jitpack.io") }
}




// --- build FocusTracker artifacts into res/raw ---
// Runs build.sh in src/main/cc/FocusTracker, then copies build/FBR.dex,
// build/Focus and build/FocusSocket.so into res/raw.
val buildFocusRelay by tasks.registering {
    group = "build"
    description = "Build FocusTracker artifacts via build.sh and copy into res/raw"

    val srcDir = file("src/main/cc/FocusTracker")

    inputs.dir(srcDir)
    outputs.upToDateWhen { false }

    doLast {
        val proc = ProcessBuilder("sh", "build.sh")
            .directory(srcDir)
            .inheritIO()
            .start()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("FocusTracker build.sh failed with exit $exit")

        val pairs = listOf(
            File(srcDir, "build/FBR.dex")        to file("src/main/res/raw/fbr"),
            File(srcDir, "build/Focus")          to file("src/main/res/raw/focus"),
            File(srcDir, "build/FocusSocket.so") to file("src/main/res/raw/focusocket")
        )
        pairs.forEach { (src, dst) ->
            if (!src.exists()) throw GradleException("build.sh did not produce ${src.absolutePath}")
            dst.parentFile.mkdirs()
            src.copyTo(dst, overwrite = true)
            logger.lifecycle("FocusTracker: ${dst.absolutePath} (${dst.length()} bytes)")
        }
    }
}

tasks.named("preBuild").configure { dependsOn(buildFocusRelay) }

// --- build idm kernel module from cc/idm/ into res/raw/idm ---
val buildIdmKo by tasks.registering {
    group = "build"
    description = "Build idm.ko (kernel module) and copy into res/raw/idm"

    val idmDir = file("src/main/cc/idm")
    val outKo = File(idmDir, "idm.ko")
    val resRawIdm = file("src/main/res/raw/idm")

    outputs.upToDateWhen { false }

    doLast {
        ProcessBuilder("make", "clean")
            .directory(idmDir)
            .redirectErrorStream(true)
            .start()
            .also { it.waitFor() }

        if (outKo.exists()) outKo.delete()

        val proc = ProcessBuilder("make")
            .directory(idmDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("idm make failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outKo.exists()) throw GradleException("idm.ko not produced by make")
        resRawIdm.parentFile.mkdirs()
        outKo.copyTo(resRawIdm, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildIdmKo) }

// --- build SignalShield kernel module from cc/SignalShield/ into res/raw/signalshield ---
val buildSignalShieldKo by tasks.registering {
    group = "build"
    description = "Build SignalShield.ko (kernel module) and copy into res/raw/signalshield"

    val shieldDir = file("src/main/cc/SignalShield")
    val outKo = File(shieldDir, "SignalShield.ko")
    val resRaw = file("src/main/res/raw/signalshield")

    outputs.upToDateWhen { false }

    doLast {
        ProcessBuilder("make", "clean")
            .directory(shieldDir)
            .redirectErrorStream(true)
            .start()
            .also { it.waitFor() }

        if (outKo.exists()) outKo.delete()

        val proc = ProcessBuilder("make")
            .directory(shieldDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("SignalShield make failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outKo.exists()) throw GradleException("SignalShield.ko not produced by make")
        resRaw.parentFile.mkdirs()
        outKo.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildSignalShieldKo) }

// --- build Connector kernel module from cc/USBC/ into res/raw/connector ---
val buildConnectorKo by tasks.registering {
    group = "build"
    description = "Build Connector.ko (kernel module) and copy into res/raw/connector"

    val srcDir = file("src/main/cc/USBC")
    val outKo = File(srcDir, "Connector.ko")
    val resRaw = file("src/main/res/raw/connector")

    outputs.upToDateWhen { false }

    doLast {
        ProcessBuilder("make", "clean")
            .directory(srcDir)
            .redirectErrorStream(true)
            .start()
            .also { it.waitFor() }

        if (outKo.exists()) outKo.delete()

        val proc = ProcessBuilder("make")
            .directory(srcDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("Connector make failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outKo.exists()) throw GradleException("Connector.ko not produced by make")
        resRaw.parentFile.mkdirs()
        outKo.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildConnectorKo) }

// --- build usbc.so from cc/USBC/usbc.c via NDK into res/raw/usbc ---
val buildUsbcSo by tasks.registering {
    group = "build"
    description = "Build usbc.so (NDK) and copy into res/raw/usbc"

    val srcDir = file("src/main/cc/USBC")
    val outSo = File(srcDir, "usbc.so")
    val resRaw = file("src/main/res/raw/usbc")

    outputs.upToDateWhen { false }

    doLast {
        val ndkDir = android.ndkDirectory
        val clang = File(ndkDir,
            "toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang")
        if (!clang.exists()) throw GradleException("NDK clang not found at ${clang.absolutePath}")

        if (outSo.exists()) outSo.delete()

        val proc = ProcessBuilder(
            clang.absolutePath,
            "-shared", "-fPIC", "-O2", "-Wall",
            "-o", outSo.absolutePath,
            File(srcDir, "usbc.c").absolutePath
        ).redirectErrorStream(true).start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("usbc.so clang failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outSo.exists()) throw GradleException("usbc.so not produced by clang")
        resRaw.parentFile.mkdirs()
        outSo.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildUsbcSo) }

// --- build FrameBlocker kernel module from cc/FrameBlocker/ into res/raw/frameblocker ---
val buildFrameBlockerKo by tasks.registering {
    group = "build"
    description = "Build FrameBlocker.ko (kernel module) and copy into res/raw/frameblocker"

    val fbDir = file("src/main/cc/FrameBlocker")
    val outKo = File(fbDir, "FrameBlocker.ko")
    val resRaw = file("src/main/res/raw/frameblocker")

    outputs.upToDateWhen { false }

    doLast {
        ProcessBuilder("make", "clean")
            .directory(fbDir)
            .redirectErrorStream(true)
            .start()
            .also { it.waitFor() }

        if (outKo.exists()) outKo.delete()

        val proc = ProcessBuilder("make")
            .directory(fbDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("FrameBlocker make failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outKo.exists()) throw GradleException("FrameBlocker.ko not produced by make")
        resRaw.parentFile.mkdirs()
        outKo.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildFrameBlockerKo) }

// buildSecontext: runs secontext build.sh and moves the tool to res/raw/secontext; calls bash, copyTo and delete
val buildSecontext by tasks.registering {
    group = "build"
    description = "Build secontext via build.sh and move it into res/raw/secontext"

    val srcDir = file("src/main/cc/secontext")
    val outBin = File(srcDir, "build/secontext")
    val resRaw = file("src/main/res/raw/secontext")

    outputs.upToDateWhen { false }

    doLast {
        val proc = ProcessBuilder("bash", "build.sh")
            .directory(srcDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("secontext build.sh failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outBin.exists()) throw GradleException("secontext not produced by build.sh")
        resRaw.parentFile.mkdirs()
        outBin.copyTo(resRaw, overwrite = true)
        outBin.delete()
    }
}

tasks.named("preBuild").configure { dependsOn(buildSecontext) }

// buildBackup: runs backup build.sh and copies the binary to res/raw/backup; calls bash and copyTo
val buildBackup by tasks.registering {
    group = "build"
    description = "Build backup daemon via build.sh and copy it into res/raw/backup"

    val srcDir = file("src/main/cc/backup/backup")
    val outBin = File(srcDir, "build/backup")
    val resRaw = file("src/main/res/raw/backup")

    outputs.upToDateWhen { false }

    doLast {
        val proc = ProcessBuilder("bash", "build.sh")
            .directory(srcDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("backup build.sh failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outBin.exists()) throw GradleException("backup not produced by build.sh")
        resRaw.parentFile.mkdirs()
        outBin.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildBackup) }

// buildRestore: runs restore build.sh and copies the binary to res/raw/restore; calls bash and copyTo
val buildRestore by tasks.registering {
    group = "build"
    description = "Build restore daemon via build.sh and copy it into res/raw/restore"

    val srcDir = file("src/main/cc/backup/restore")
    val outBin = File(srcDir, "build/restore")
    val resRaw = file("src/main/res/raw/restore")

    outputs.upToDateWhen { false }

    doLast {
        val proc = ProcessBuilder("bash", "build.sh")
            .directory(srcDir)
            .redirectErrorStream(true)
            .start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("restore build.sh failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outBin.exists()) throw GradleException("restore not produced by build.sh")
        resRaw.parentFile.mkdirs()
        outBin.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildRestore) }

// buildLocalBlaster: runs LocalBlaster build.sh with NDK_DIR set and copies build/LocalBlaster to res/raw/localblaster; calls bash and copyTo
val buildLocalBlaster by tasks.registering {
    group = "build"
    description = "Build LocalBlaster via build.sh and copy it into res/raw/localblaster"

    val srcDir = file("src/main/cc/LocalBlaster")
    val outBin = File(srcDir, "build/LocalBlaster")
    val resRaw = file("src/main/res/raw/localblaster")

    outputs.upToDateWhen { false }

    doLast {
        val pb = ProcessBuilder("bash", "build.sh")
            .directory(srcDir)
            .redirectErrorStream(true)
        pb.environment()["NDK_DIR"] = android.ndkDirectory.absolutePath
        val proc = pb.start()
        val output = proc.inputStream.bufferedReader().readText()
        val exit = proc.waitFor()
        if (exit != 0) throw GradleException("LocalBlaster build.sh failed with exit $exit:\n$output")
        logger.lifecycle(output)

        if (!outBin.exists()) throw GradleException("LocalBlaster not produced by build.sh")
        resRaw.parentFile.mkdirs()
        outBin.copyTo(resRaw, overwrite = true)
    }
}

tasks.named("preBuild").configure { dependsOn(buildLocalBlaster) }





dependencies {
    compileOnly(files("../../hidden-stubs/hidden-stubs.jar"))
    implementation("androidx.startup:startup-runtime:1.1.1")
    implementation("androidx.lifecycle:lifecycle-process:2.8.7")
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.security:security-crypto:1.1.0-alpha06")
    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.compose.material:material-icons-extended")
    implementation("sh.calvin.reorderable:reorderable:2.4.0")
    implementation("org.maplibre.gl:android-sdk:13.6.1")
}



// --- strip debug symbols from every ELF in res/raw (skips .ko) ---
val stripResRaw by tasks.registering {
    group = "build"
    description = "Strip debug symbols from every ELF binary in src/main/res/raw (skips .ko)"
    outputs.upToDateWhen { false }
    mustRunAfter(tasks.matching {
        it.name.contains("ExternalNative", true) ||
        it.name.contains("CMake", true) ||

        it.name == "buildFocusRelay" ||
        it.name == "buildIdmKo" ||
        it.name == "buildSignalShieldKo" ||
        it.name == "buildConnectorKo" ||
        it.name == "buildUsbcSo" ||
        it.name == "buildFrameBlockerKo" ||
        it.name == "buildBackup" ||
        it.name == "buildRestore" ||
        it.name == "buildLocalBlaster" ||
        it.name == "buildSecontext"
    })
    doLast {
        val strip = File(android.ndkDirectory, "toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip")
        if (!strip.exists()) throw GradleException("llvm-strip not found: ${strip.absolutePath}")
        val rawDir = file("src/main/res/raw")
        if (!rawDir.exists()) throw GradleException("res/raw missing: ${rawDir.absolutePath}")
        var count = 0
        var saved = 0L
        rawDir.listFiles()?.forEach { f ->
            if (!f.isFile || f.length() < 4) return@forEach
            if (f.name.endsWith(".ko")) return@forEach
            val magic = f.inputStream().use { it.readNBytes(4) }
            if (magic.size != 4) return@forEach
            if (magic[0] != 0x7f.toByte() || magic[1] != 'E'.code.toByte() ||
                magic[2] != 'L'.code.toByte() || magic[3] != 'F'.code.toByte()) return@forEach
            val before = f.length()
            ProcessBuilder(strip.absolutePath, "--strip-unneeded", f.absolutePath)
                .inheritIO().start().waitFor()
                .let { if (it != 0) throw GradleException("llvm-strip failed on ${f.name}") }
            val after = f.length()
            if (before > after) saved += (before - after)
            count++
        }
        if (count == 0) throw GradleException("stripResRaw found no ELF files - task dependency ordering is wrong")
        logger.lifecycle("stripResRaw: stripped $count ELF files in res/raw, saved ${saved / 1024 / 1024} MB")
    }
}

tasks.matching { it.name.startsWith("merge") && it.name.endsWith("Resources") }.configureEach { dependsOn(stripResRaw) }
