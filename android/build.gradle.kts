// Root-level Gradle configuration for the admin Android build. Redirects all
// project build outputs into a single top-level build directory, ensures the
// :app subproject is fully evaluated before the root project resolves, and
// registers a clean task that deletes the entire build directory.
allprojects {
    repositories {
        maven { url = uri("${rootProject.projectDir}/local_maven") }
        google()
        mavenCentral()
    }
}

// function:newBuildDir — computes the root build directory path two levels up from the current project and assigns it to the root project's layout.
val newBuildDir: Directory =
    rootProject.layout.buildDirectory
        .dir("../../build")
        .get()
rootProject.layout.buildDirectory.value(newBuildDir)

subprojects {
    // function:subprojects block 1 — redirects each subproject's build output directory into a subfolder named after the project inside the root build dir.
    val newSubprojectBuildDir: Directory = newBuildDir.dir(project.name)
    project.layout.buildDirectory.value(newSubprojectBuildDir)
}
subprojects {
    // function:subprojects block 2 — ensures the :app subproject is fully evaluated before the root project to maintain build order.
    project.evaluationDependsOn(":app")
}

// function:tasks.register<Delete>("clean") — registers a clean task that deletes the entire root build directory. calls: delete().
tasks.register<Delete>("clean") {
    delete(rootProject.layout.buildDirectory)
}