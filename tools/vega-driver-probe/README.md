# Vega Vulkan Driver Probe (Windows x64)

Independent experimental correctness tests, not a macOS or QEMU component.
Requires the installed Vulkan GPU driver; no custom environment variables.
Close GPU-heavy applications and stop the VM before testing. A defective driver
can still reset or lose the device while running valid shaders.

Extract all files to one directory and run:
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\run-probes.ps1
```

Or run one case directly (recommended for an unstable driver):
```powershell
.\reims-vgpu-driver-probe.exe descriptor-u32
.\reims-vgpu-driver-probe.exe bda-u16-word
```

The tool automatically prefers a recognized Windows Vega APU, prints every
enumerated GPU and the selected PCI ID/driver, uses one queue and one bounded
64-thread dispatch per process. It compares every output to a known CPU
reference, counts zero and untouched values, and times out a fence after 10s.
The wrapper stops after device loss, timeout or unexpected process exit.
It never retries a failed GPU submission.

| Case | Meaning |
|---|---|
| descriptor-u32 | Ordinary storage-buffer descriptor baseline |
| bda-u32 | 32-bit buffer-reference load |
| bda-u16-typed | Typed 16-bit buffer reference in push constants |
| bda-u16-u64 | Integer address converted to 16-bit reference |
| bda-u16-word | Aligned 32-bit loads with 16-bit extraction |
| bda-u8-typed | Typed 8-bit buffer reference |
| bda-u8-word | Aligned 32-bit loads with 8-bit extraction |

Exit codes: 0 correct, 1 mismatch, 77 unsupported, 3 device lost, 124
fence timeout, 2 other error. See driver-probe.log. Each shader is validated
with spirv-val in CI and its assembly is included for inspection. CI builds
on a runner without the target Vega GPU; compiling or passing spirv-val is
not proof of driver correctness. No validation layer is required on the host.
These tests exercise narrow buffer access, not every AMD bug. In particular,
image/sampler descriptor indexing, divergent barriers, feedback loops,
FP16 arithmetic, and imported-memory/linear-image tests are not yet covered.
