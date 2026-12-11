package com.morgana.artgen.sprite.hero

/**
 * The poser's joints as screen positions, for tools that animate other art with the same motion (motion transfer:
 * `artgen/rd/rdbuild` bends a hand-drawn keyframe at the hips, knees, shoulders and elbows to follow them).
 *
 * Each joint is `[x, y, depth]` in cell pixels (x right, y down, depth toward the viewer), placed exactly where
 * [HeroRenderer] draws it for the same look, facing, state and frame. Index 0 of a paired joint is the main
 * (weapon) side. `tip0`/`tip1` are points one unit of blade length along each hand's grip, so a tool can aim a
 * held weapon the way the poser does.
 */
object HeroPoseExport {
    val JOINTS = listOf(
        "hip", "chest", "head",
        "shoulder0", "shoulder1", "elbow0", "elbow1", "hand0", "hand1",
        "hipJoint0", "hipJoint1", "knee0", "knee1", "ankle0", "ankle1",
        "tip0", "tip1"
    )

    /** Joints of one frame, keyed by the names in [JOINTS]. */
    fun joints(look: HeroLook, facing: HeroFacing, state: HeroState, frame: Int, frames: Int, cellW: Int, cellH: Int): Map<String, FloatArray> {
        val sk = Skeleton(look)
        val pose = HeroPoser.pose(sk, look.attack, state, frame, frames)
        val scale = cellH / 48f
        val view = View(facing, cellW / 2f, cellH - 2f * scale, scale)
        fun p(v: V3) = floatArrayOf(view.sx(v), view.sy(v), view.depth(v))
        val blade = 8f
        return linkedMapOf(
            "hip" to p(pose.hip), "chest" to p(pose.chest), "head" to p(pose.head),
            "shoulder0" to p(pose.shoulder[0]), "shoulder1" to p(pose.shoulder[1]),
            "elbow0" to p(pose.elbow[0]), "elbow1" to p(pose.elbow[1]),
            "hand0" to p(pose.hand[0]), "hand1" to p(pose.hand[1]),
            "hipJoint0" to p(pose.hipJoint[0]), "hipJoint1" to p(pose.hipJoint[1]),
            "knee0" to p(pose.knee[0]), "knee1" to p(pose.knee[1]),
            "ankle0" to p(pose.ankle[0]), "ankle1" to p(pose.ankle[1]),
            "tip0" to p(pose.hand[0] + pose.grip[0] * blade), "tip1" to p(pose.hand[1] + pose.grip[1] * blade)
        )
    }

    /** Every frame of [look] as JSON: `{"cell":[w,h],"frames":{"idle":2,...},"rows":{"down":{"idle":[{joint:[x,y,d]}...]}}}`. */
    fun json(look: HeroLook, frames: Map<HeroState, Int>, cellW: Int, cellH: Int): String {
        val rows = listOf(HeroFacing.S to "down", HeroFacing.W to "left", HeroFacing.E to "right", HeroFacing.N to "up")
        fun num(f: Float) = "%.3f".format(java.util.Locale.ROOT, f)
        val sb = StringBuilder()
        sb.append("{\"cell\":[").append(cellW).append(',').append(cellH).append("],\"frames\":{")
        sb.append(HeroState.entries.joinToString(",") { "\"${it.key}\":${frames[it] ?: 0}" }).append("},\"rows\":{")
        sb.append(rows.joinToString(",") { (facing, name) ->
            "\"$name\":{" + HeroState.entries.joinToString(",") { state ->
                val n = frames[state] ?: 0
                "\"${state.key}\":[" + (0 until n).joinToString(",") { f ->
                    "{" + joints(look, facing, state, f, n, cellW, cellH).entries.joinToString(",") { (k, v) ->
                        "\"$k\":[${num(v[0])},${num(v[1])},${num(v[2])}]"
                    } + "}"
                } + "]"
            } + "}"
        })
        sb.append("}}")
        return sb.toString()
    }
}
