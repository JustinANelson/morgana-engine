val junitVersion: String by project

// Repository tooling (wiki lint/index/impact). Depends on nothing else in the project.
dependencies {
    implementation("org.yaml:snakeyaml:2.3")

    testImplementation("org.junit.jupiter:junit-jupiter:$junitVersion")
    testRuntimeOnly("org.junit.platform:junit-platform-launcher")
}

fun registerWikiTool(taskName: String, taskDescription: String, command: String) {
    tasks.register<JavaExec>(taskName) {
        group = "morgana"
        description = taskDescription
        classpath = sourceSets["main"].runtimeClasspath
        mainClass.set("com.morgana.devtools.wiki.WikiToolKt")
        workingDir = rootProject.projectDir
        // Extra flags, e.g.: .\gradlew.bat :dev-tools:wikiImpact -PwikiArgs="--git HEAD~1"
        args = listOf(command) + (findProperty("wikiArgs")?.toString()?.split(" ")?.filter { it.isNotBlank() } ?: emptyList())
    }
}

registerWikiTool("wikiLint", "Lint the OKF wiki: conformance, links, code references, index freshness", "lint")
registerWikiTool("wikiIndex", "Regenerate wiki/index.md from page frontmatter", "index")
registerWikiTool("wikiImpact", "List wiki pages affected by changed source files (-PwikiArgs=\"--git <ref>\" or file paths)", "impact")

// EngineBoundaryTest and SourceFileSizeTest read source files across the repo, which Gradle cannot see as inputs: without this
// declaration the test task counted as up to date and silently did not re-run when sources changed.
tasks.test {
    inputs.files(
        rootProject.fileTree(rootProject.projectDir) {
            include(
                "config/source-size-limits.json",
                "*/src/main/**/*.kt",
                "*/src/main/**/*.java",
                "*/src/test/**/*.kt",
                "*/src/test/**/*.java",
                "*/build.gradle.kts",
                "client-cpp/src/**/*.cpp",
                "client-cpp/src/**/*.hpp",
                "client-cpp/src/**/*.h",
                "client-cpp/assets/lang/*.json",
                "client-cpp/tests/**/*.cpp",
                "client-cpp/tests/**/*.hpp",
                "tools/**/*.mjs",
                "tools/**/*.js",
                "tools/**/*.py",
                "smoke-test/**/*.mjs",
                "smoke-test/**/*.js",
                "engine-server/admin/**/*.js",
                "engine-*/**/*.cpp",
                "engine-*/**/*.hpp",
            )
            exclude(
                "**/build/**",
                "**/node_modules/**",
                "**/.venv/**",
                "artgen/comfyui/**",
                "artgen/rd/**",
            )
        }
    ).withPropertyName("engineSources")
}

// The repository verification gate includes the wiki.
tasks.named("check") {
    dependsOn("wikiLint")
}
