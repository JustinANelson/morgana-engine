package com.morgana.domain

import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.LightingProfile
import com.morgana.domain.game.MorganaClassic
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class LightingProfileTest {

    @Test
    fun `defaults are conservative and validator enforces 0 to 1 ranges`() {
        val d = LightingProfile()
        assertFalse(d.dynamicShadows)
        assertEquals(0.35f, d.shadowSoftness)
        assertEquals(0.0f, d.bloomIntensity)
        assertFalse(d.waterReflections)
        assertFalse(d.gpuPreferred)

        val ok = MorganaClassic.definition.copy(
            lighting = LightingProfile(
                dynamicShadows = true,
                shadowSoftness = 0.25f,
                bloomIntensity = 0.6f,
                waterReflections = true,
                gpuPreferred = true
            )
        )
        assertTrue(GameDefinitionValidator.validate(ok).isEmpty())

        val bad = MorganaClassic.definition.copy(
            lighting = LightingProfile(shadowSoftness = -0.1f, bloomIntensity = 1.5f)
        )
        val issues = GameDefinitionValidator.validate(bad)
        assertTrue(issues.any { it.pointer == "/lighting/shadowSoftness" })
        assertTrue(issues.any { it.pointer == "/lighting/bloomIntensity" })
    }
}
