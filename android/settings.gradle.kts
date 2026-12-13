// Configures Maven repositories (Google, Maven Central, JitPack, Gradle Plugin Portal),
// applies the Android and Kotlin Gradle plugins, and declares :app as the sole
// module in this Android build.
pluginManagement {
    repositories {
        maven { url = uri("local_maven") }
        google()
        mavenCentral()
        maven { url = uri("https://jitpack.io") }
        gradlePluginPortal()
    }
}

plugins {
    id("com.android.application") version "9.0.1" apply false
    id("org.jetbrains.kotlin.android") version "2.3.20" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.3.20" apply false
}

include(":app")