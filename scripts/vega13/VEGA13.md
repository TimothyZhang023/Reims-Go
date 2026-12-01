# Vega v13 targeted experiments

Baseline: reims-vgpu 3731afd9b13416a24f74ec27a90b3913aef2dcc0, Metal2Vulkan 89fb4207967f7a354d3ae96b9d5f09d3ba852ad4; reported working v12 profile 0x02a (graphics_noopt, ordinary_shapes, staged_present). Native feedback loop, native compute/own kernels, normal storage selection, D3D11 import and uninstrumented QMP remain enabled as upstream. The six retired workarounds and their control logic are removed, not merely disabled. Fresh v13 cache per behavioural profile; no compile-helper policy changes because compute and feature floor are native.

The three settings in qemu/bin/vega13.conf are read once on the targeted Windows Vega APUs. Missing/invalid file restores the reported working profile. Stop the VM (not Windows), edit, restart. 1/0 alias all/off. trace=1 is optional bounded diagnostics; no pixel capture, no per-draw logging, no upload.

| Setting | Values | Meaning |
| --- | --- | --- |
| graphics_noopt | all, off, bda, vertex_bda, fragment_bda, nonuniform, image, digest:<64 hex> | Whole graphics pipeline flag selected from actual specialized SPIR-V module traits or exact content digest. BDA includes physical pointer declarations and conversions; NonUniform is explicit decoration; image is core image sample/fetch/read/write/query opcodes. Module-level heuristic, not entry-point reachability proof. |
| ordinary_shapes | all, off, large, color4, plain, storage, heap_clear | all forces ordinary; off restores normal placed eligibility; large >= 524288 pixels; color4 plane 0 / 4 bytes per texel (not necessarily BGRA); plain/storage based on ShapeKey; heap_clear keeps heap binding and alias tracking, adds initial zero only for fresh IOSurface heap images. |
| staged_present | all, off, single, resize, shader | all is v12 two-encoder buffer bridge; off direct; single retains two buffer transfers in one encoder; resize stages first 12 eligible copies after geometry change; shader forces existing sampled display path for presented surfaces. The fixed-mode scale path already uses shader on size mismatch. |
| trace | 0, 1 | Per translated graphics content digest, opcode traits, chosen flag; first 128 shape decisions; changed eligible copy dimensions. |

Run from qemu/bin:
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega13.ps1 -Reset
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega13.ps1 -Reset -Shapes heap_clear -Trace 1
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega13.ps1 -Reset -Present single -Trace 1
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega13.ps1 -Reset -Graphics fragment_bda -Trace 1
```

First establish the baseline; then reset before each independent trial. Test desktop, repeated resize/maximize/restore, macOS display settings, video, cold and warm caches, no GPU loss; note actual profile in startup log. Recommended sequence: Shapes heap_clear then large then color4 then plain/storage, Present single then resize then shader then off, Graphics bda then fragment_bda/vertex_bda then nonuniform/image; use trace to identify digests (a single digest may be insufficient). Stop at black screen or hang; restore defaults. Combine successful modes only after separate tests; test combined profile again. Compare warmed-cache FPS and allocation/attachment/copy metrics. A previously observed D3D11 issue may still require separate investigation if it returns.

Interpretation: heap_clear passing while off fails supports initialization/homing, not necessarily dedicated allocation. single passing while off fails supports copy path/transition rather than encoder boundary; resize passing implies workaround may be restricted to the transition window (also test after 12 frames). shader passing offers a candidate without buffer bridge but has its own costs. Narrow graphics selectors support targeting a structural shader family, not proof of driver miscompilation; a minimal SPIR-V replay with validated resource lifetime, empty caches and optimized/noopt output comparison is still needed. Upstream forbids permanent device-ID workarounds; this is an alpha test build only.
