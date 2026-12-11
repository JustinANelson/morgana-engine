package com.morgana.artgen.rd

import java.io.InputStream
import java.io.PrintStream
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Launches the local RD Flow 64 Python tooling in `artgen/rd/` using its isolated `.venv`.
 */
object RdFlowRunner {

    private const val MARKER_SCRIPT = "rdflow_cli.py"

    fun resolveRdDir(
        startDir: Path = Paths.get("").toAbsolutePath().normalize(),
        envHome: String? = System.getenv("MORGANA_RD_HOME")
    ): Path? {
        if (!envHome.isNullOrBlank()) {
            val envPath = Paths.get(envHome).toAbsolutePath().normalize()
            if (Files.isRegularFile(envPath.resolve(MARKER_SCRIPT))) return envPath
        }
        var cur: Path? = startDir.toAbsolutePath().normalize()
        while (cur != null) {
            val direct = cur.resolve("rd")
            if (Files.isRegularFile(direct.resolve(MARKER_SCRIPT))) return direct
            val underArtgen = cur.resolve("artgen").resolve("rd")
            if (Files.isRegularFile(underArtgen.resolve(MARKER_SCRIPT))) return underArtgen
            cur = cur.parent
        }
        return null
    }

    fun resolvePython(rdDir: Path): Path? {
        val venv = rdDir.resolve("rd-flow-64").resolve(".venv")
        val candidates = listOf(
            venv.resolve("Scripts").resolve("python.exe"),
            venv.resolve("bin").resolve("python")
        )
        return candidates.firstOrNull { Files.isRegularFile(it) }
    }

    fun run(
        scriptName: String,
        args: List<String>,
        out: PrintStream = System.out,
        err: PrintStream = System.err,
        rdDirOverride: Path? = null
    ): Int {
        val rdDir = rdDirOverride ?: resolveRdDir()
        if (rdDir == null) {
            err.println("RD Flow 64 tooling not found (expected artgen/rd/$MARKER_SCRIPT or MORGANA_RD_HOME).")
            return 1
        }
        val script = rdDir.resolve(scriptName)
        if (!Files.isRegularFile(script)) {
            err.println("Missing RD Flow script: $script")
            return 1
        }
        val python = resolvePython(rdDir)
        if (python == null) {
            err.println("Missing RD Flow 64 Python venv under ${rdDir.resolve("rd-flow-64").resolve(".venv")}.")
            err.println("See artgen/rd/README.md for setup instructions.")
            return 1
        }

        val command = buildList {
            add(python.toAbsolutePath().toString())
            add(script.toAbsolutePath().toString())
            addAll(args)
        }
        val pb = ProcessBuilder(command)
        pb.environment()["PYTHONUNBUFFERED"] = "1"
        val proc = pb.start()

        val tOut = Thread { pipe(proc.inputStream, out) }.apply { isDaemon = true; start() }
        val tErr = Thread { pipe(proc.errorStream, err) }.apply { isDaemon = true; start() }
        val exitCode = proc.waitFor()
        tOut.join(5000)
        tErr.join(5000)
        return exitCode
    }

    private fun pipe(src: InputStream, dst: PrintStream) {
        val buf = ByteArray(4096)
        while (true) {
            val n = src.read(buf)
            if (n < 0) break
            dst.write(buf, 0, n)
            dst.flush()
        }
    }
}
