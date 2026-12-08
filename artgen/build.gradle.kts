plugins {
    application
}

val junitVersion: String by project

// Procedural pixel-art generation: overworld and themed tile sets, autotiles, props and structures, paper-doll
// characters and monsters, JSON tileset specs, and a command-line tool (`:artgen:run`). Pure Kotlin: no engine
// runtime dependency, so headless tools and plain unit tests can all use the generators. Images are
// TileImage (packed RGBA8888). Only the `cli` and `export` packages touch the file system.
application {
    mainClass.set("com.morgana.artgen.cli.ArtGenCliKt")
}

dependencies {
    testImplementation("org.junit.jupiter:junit-jupiter:$junitVersion")
    testRuntimeOnly("org.junit.platform:junit-platform-launcher")
}

// `.\gradlew.bat :artgen:run --args="..."` runs from the repository root so relative `--out` paths land where the caller
// expects; `-q` hides Gradle's own chatter.
tasks.named<JavaExec>("run") {
    workingDir = rootProject.projectDir
}
