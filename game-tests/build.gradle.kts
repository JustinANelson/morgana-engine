val coroutinesVersion: String by project
val junitVersion: String by project

// Tests of the shipped games/blank starter (and optional sibling ../morgana-games/ showcase games when checked out).
// They load a game folder on a temp copy and check its data, scripts, balance and rules against the engine.
// Kept apart from the engine modules so engine tests never depend on one particular game.
dependencies {
    testImplementation(project(":core-domain"))
    testImplementation(testFixtures(project(":core-domain")))
    testImplementation(project(":shared-protocol"))
    testImplementation(project(":server-persistence"))
    testImplementation(project(":server-app"))
    testImplementation(project(":script-luak"))
    testImplementation("org.jetbrains.kotlinx:kotlinx-coroutines-core:$coroutinesVersion")
    testImplementation("org.junit.jupiter:junit-jupiter:$junitVersion")
    testRuntimeOnly("org.junit.platform:junit-platform-launcher")
}

tasks.withType<Test> {
    workingDir = rootProject.projectDir
}
