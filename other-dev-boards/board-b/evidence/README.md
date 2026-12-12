# Board B historical host analysis helpers

These five standard-library modules are copied from
`hrtim-demotest-v2/evidence/` in the same workspace so the retained Board B
host utilities can import their analysis dependencies from this project.
`host/record.py` uses `capture`, `metrology`, `waveforms`, and `recovery`;
`capture.py` also imports `records.py`. Their original byte hashes before
local style cleanup were:

| File | Original SHA-256 |
| --- | --- |
| `capture.py` | `9d98c0b62e90b2615ccc55a32edb5bc2a1559f6db506c00db5eca77f89ebb1b4` |
| `metrology.py` | `f5b03d9fc8fac6b4d022e92aed7f6d6401f34955428ed118bf78e4e21565f6af` |
| `records.py` | `f974ee3996ebded570445b38e9d764fbc2856792bd9fb39b2e321e3cad8080eb` |
| `recovery.py` | `f35adc6615421099f2da83f47a829898803dcf7a739d3c03e755ee046f11b5e8` |
| `waveforms.py` | `8f97fca7e85258ec1b32610e0a4cafd9e2230e932aefd7ca1f3103d6d6cafa61` |

These helpers are historical offline analysis code. They are separate from
the new Board B firmware target emulator and its physical qualification.
