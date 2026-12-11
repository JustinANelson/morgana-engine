"""rd-build: a reproducible sprite pipeline on top of RD Flow 64.

RD Flow 64 draws designs and keyframes; everything after the pick is deterministic and needs only numpy and Pillow:

    spec (style + identity + pose blocks)  ->  captions
    explore / edit (GPU)                   ->  ranked candidates          (build/rd/<name>/candidates)
    pick                                   ->  lock file + raw keyframe   (art-src/rd/<name>/)
    build (no GPU)                         ->  finish -> part rig -> overrides -> game sheet, paperdolls, report
    export-aseprite / import-aseprite      ->  hand clean-up round trip as frame overrides
    lint                                   ->  sheet checks for CI and `validate`

Only `sampler.py` imports torch; every other module runs on a plain Python with numpy and Pillow.
"""

TOOL_VERSION = "1.0.0"
