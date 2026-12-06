package com.morgana.server.gui

import ch.qos.logback.classic.Logger
import ch.qos.logback.classic.LoggerContext
import ch.qos.logback.classic.spi.ILoggingEvent
import ch.qos.logback.classic.spi.ThrowableProxyUtil
import ch.qos.logback.core.AppenderBase
import org.slf4j.LoggerFactory
import java.util.concurrent.atomic.AtomicLong

/**
 * A single log line captured for the optional server GUI console.
 */
data class LogEntry(
    val timestampMillis: Long,
    val level: String,
    val logger: String,
    val message: String
)

/**
 * Thread-safe bounded ring buffer of server log entries with level and substring filtering.
 */
class ServerLogBuffer(private val maxEntries: Int = 2000) {
    init {
        require(maxEntries > 0) { "maxEntries must be positive" }
    }

    private val entries = ArrayDeque<LogEntry>(maxEntries.coerceAtMost(256))
    private val version = AtomicLong(0L)

    @Synchronized
    fun append(level: String, logger: String, message: String, timestampMillis: Long = System.currentTimeMillis()) {
        if (entries.size >= maxEntries) {
            entries.removeFirst()
        }
        entries.addLast(
            LogEntry(
                timestampMillis = timestampMillis,
                level = level.uppercase(),
                logger = logger,
                message = message
            )
        )
        version.incrementAndGet()
    }

    @Synchronized
    fun snapshot(minLevel: String = "ALL", filter: String = ""): List<LogEntry> {
        val threshold = levelRank(minLevel)
        val query = filter.trim()
        return entries.filter { entry ->
            levelRank(entry.level) >= threshold &&
                (query.isEmpty() ||
                    entry.message.contains(query, ignoreCase = true) ||
                    entry.logger.contains(query, ignoreCase = true) ||
                    entry.level.contains(query, ignoreCase = true))
        }
    }

    @Synchronized
    fun clear() {
        entries.clear()
        version.incrementAndGet()
    }

    @Synchronized
    fun size(): Int = entries.size

    fun latestVersion(): Long = version.get()

    /**
     * Attaches a Logback appender to the root logger if Logback is active, returning a handle that detaches it.
     */
    fun attachToLogback(): AutoCloseable {
        val factory = LoggerFactory.getILoggerFactory()
        if (factory !is LoggerContext) {
            return AutoCloseable { }
        }
        val root = factory.getLogger(Logger.ROOT_LOGGER_NAME)
        val appender = object : AppenderBase<ILoggingEvent>() {
            override fun append(eventObject: ILoggingEvent) {
                val baseMsg = eventObject.formattedMessage ?: ""
                val throwable = eventObject.throwableProxy?.let { ThrowableProxyUtil.asString(it) }
                val fullMsg = if (throwable.isNullOrBlank()) baseMsg else "$baseMsg\n$throwable".trimEnd()
                val shortLogger = eventObject.loggerName?.substringAfterLast('.') ?: "server"
                append(
                    level = eventObject.level.toString(),
                    logger = shortLogger,
                    message = fullMsg,
                    timestampMillis = eventObject.timeStamp
                )
            }
        }
        appender.name = "SERVER_GUI_BUFFER_${System.identityHashCode(this)}"
        appender.context = factory
        appender.start()
        root.addAppender(appender)
        return AutoCloseable {
            root.detachAppender(appender)
            appender.stop()
        }
    }

    private fun levelRank(level: String): Int = when (level.uppercase()) {
        "TRACE" -> 0
        "DEBUG" -> 1
        "INFO" -> 2
        "WARN" -> 3
        "ERROR" -> 4
        else -> -1 // "ALL" or unknown shows everything
    }
}
