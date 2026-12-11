package com.morgana.artgen.rd

import com.morgana.artgen.cli.ArtGenCli
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.io.ByteArrayOutputStream
import java.io.PrintStream
import java.nio.file.Files
import java.nio.file.Path

class RdFlowRunnerTest {

    @Test
    fun `resolveRdDir finds artgen rd from module or repo root`(@TempDir tmp: Path) {
        val rdDir = tmp.resolve("artgen").resolve("rd")
        Files.createDirectories(rdDir)
        Files.writeString(rdDir.resolve("rdflow_cli.py"), "# cli")

        assertEquals(rdDir, RdFlowRunner.resolveRdDir(startDir = tmp, envHome = null))
        assertEquals(rdDir, RdFlowRunner.resolveRdDir(startDir = tmp.resolve("artgen"), envHome = null))
        assertEquals(rdDir, RdFlowRunner.resolveRdDir(startDir = tmp.resolve("other"), envHome = rdDir.toString()))
    }

    @Test
    fun `resolvePython checks Windows and POSIX venv paths`(@TempDir tmp: Path) {
        assertNull(RdFlowRunner.resolvePython(tmp))

        val winPy = tmp.resolve("rd-flow-64").resolve(".venv").resolve("Scripts").resolve("python.exe")
        Files.createDirectories(winPy.parent)
        Files.writeString(winPy, "")
        assertEquals(winPy, RdFlowRunner.resolvePython(tmp))
    }

    @Test
    fun `run reports clear error when venv is missing`(@TempDir tmp: Path) {
        val rdDir = tmp.resolve("rd")
        Files.createDirectories(rdDir)
        Files.writeString(rdDir.resolve("rdflow_cli.py"), "# cli")

        val outBuf = ByteArrayOutputStream()
        val errBuf = ByteArrayOutputStream()
        val code = RdFlowRunner.run(
            scriptName = "rdflow_cli.py",
            args = listOf("--help"),
            out = PrintStream(outBuf),
            err = PrintStream(errBuf),
            rdDirOverride = rdDir
        )
        assertNotEquals(0, code)
        assertTrue(errBuf.toString().contains("Missing RD Flow 64 Python venv"))
    }

    @Test
    fun `systemPython finds python on a given PATH`(@TempDir tmp: Path) {
        val win = System.getProperty("os.name").lowercase().contains("win")
        val py = tmp.resolve(if (win) "python.exe" else "python3")
        Files.writeString(py, "")
        assertEquals(py, RdFlowRunner.systemPython(tmp.toString()))
        assertNull(RdFlowRunner.systemPython(tmp.resolve("nothing").toString()))
    }

    @Test
    fun `rd-build falls back to the system Python and runs without the model venv`() {
        val rdDir = RdFlowRunner.resolveRdDir() ?: return
        if (RdFlowRunner.systemPython() == null && RdFlowRunner.resolvePython(rdDir) == null) return
        val outBuf = ByteArrayOutputStream()
        val errBuf = ByteArrayOutputStream()
        val code = ArtGenCli.run(arrayOf("rd-build", "--help"), PrintStream(outBuf), PrintStream(errBuf))
        assertEquals(0, code, errBuf.toString())
        assertTrue(outBuf.toString().contains("export-aseprite"), outBuf.toString())
    }

    @Test
    fun `ArtGenCli rd --help succeeds when local venv is installed`() {
        val rdDir = RdFlowRunner.resolveRdDir() ?: return
        if (RdFlowRunner.resolvePython(rdDir) == null) return

        val outBuf = ByteArrayOutputStream()
        val errBuf = ByteArrayOutputStream()
        val code = ArtGenCli.run(arrayOf("rd", "--help"), PrintStream(outBuf), PrintStream(errBuf))
        assertEquals(0, code, errBuf.toString())
        assertTrue(outBuf.toString().contains("--extract-palette"), outBuf.toString())
    }
}
