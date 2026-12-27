# Helly task-state motion (coral saturated)

The five native atlases are derived from the **authored Helly Blender animations** and their actual transparent renders from the complete mascot release. No generated substitute, tweened screenshot, or video playback is used.

| Native state | Original source | Playback | RCDATA |
|---|---|---|---:|
| idle | Saturated Idle | 6 s repeat, breathing and blink | 340 |
| thinking | Thought | 6 s repeat, searching glance | 341 |
| navigate | Interest nod | 6 s repeat, nod/attention | 342 |
| success | Admiration | 6 s one-shot, then hold final authored frame | 343 |
| error | Boredom | 6 s repeat, visibly dejected | 344 |

Every atlas has **180 unique frames at the original 30 FPS**, a shared crop from the 512×512 source (31,33 to 471,473), and 96×96 premultiplied-alpha Lanczos resampling. Twelve columns × fifteen rows; exact 1,152×1,440 atlas dimensions. The native helper extracts only the tile being painted. It uses WIC and the existing Direct2D Canvas; there are no new runtime DLLs or decoders. Idle and the latest activity decode are cached (13,271,040 bytes of premultiplied pixel data total at most, plus small frame buffers). If the idle decode fails it uses the prior neutral coral PNG resource. The 160ms state change begins from the last actually displayed frame, and reduced-motion mode renders a fixed authored first pose.

To keep the portable executable compact, high-quality libimagequant 1.1.6 optimizes each atlas with a consistent 256-color RGBA palette; dithering is disabled to avoid temporal flicker. Full-resolution source frames remain in the project and private mascot release. A naïve FASTOCTREE palette reduced size further but visibly posterized the body, so it was rejected. The retained palette was checked at actual 96px on light and dark backgrounds. Premultiplied RGBA RMS error across every atlas is at most 1.382/255 per channel. All 900 frames remain distinct.

**Exact compressed PNG payload: 1,895,302 bytes** (idle 387,706; thought 368,076; navigation 399,778; admiration 381,909; boredom 357,833). The 96px lossless atlases were 6,694,392 bytes; this is a 71.7% asset reduction without frame decimation. The complete binary will also contain normal resources and application code; compare built binaries for the precise final delta.

Reproduce (asset build only, no runtime dependency):
```
python -m pip install Pillow==11.3.0 imagequant==1.1.6
python GLASS/tools/pack_helly_motion.py PATH_TO_FULL_MASCOT GLASS/assets/helly/motion
```

`manifest.json` records the original per-state frame sequence digest, fixed crop, output dimensions, resource ID, asset bytes and SHA-256. Native test `GLASS/tests/HellyMotion.cpp` exercises each RCDATA through WIC + Direct2D, alpha coverage, different animation frames, idle wrapping, one-shot success, reduced motion and state-transition continuity.
