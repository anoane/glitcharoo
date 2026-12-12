# Board A SENSE-step diagnostic comparison after TIM3 and Board B updates

12 December 2026. Board A remained disarmed while Board B drove a bounded
800→1,400 mV SENSE stimulus. The [raw 32-sample run](physical-active-diag-sense-after-urs-b-crlf.json)
passed with 9 samples below the configured 600-code low threshold and 23
above the 800-code high threshold. It ended with Board A off, Board B passive,
and the Board A flash journal unchanged at 2,028 used/20 free records. The
[UART transcript](physical-active-diag-sense-after-urs-b-crlf.txt) is 823
bytes, SHA-256 `df3e1b1e36f26404711af11d00b1a626f9488c281ddaf1cc5ba7723b40e56ae6`.

The ordinary [exact-index regression](physical-active-diag-regression-after-urs-b-crlf-py315.json)
against the prior [repeat transcript](physical-active-diag-sense-unsigned-fix-repeat.txt)
correctly fails. The Board B DAC step reached Board A's sampler one 40 ms
interval later, producing a 374-code difference at index 8. This reflects
host stimulus scheduling and cannot be treated as an ADC repeatability error.

The new explicit [transition-aligned regression](physical-active-diag-transition-regression-py39.json)
requires one unambiguous low-to-high crossing and at least three samples on
each plateau. With limits of one sample crossing shift, four ADC codes per
paired or extra plateau sample, and zero relative tick jitter, it passes:
the crossing moved from index 8 to 9, all 32 samples are accounted for,
the maximum plateau difference is four codes, and relative tick jitter is
zero. The [Python 3.9](physical-active-diag-transition-regression-py39.json)
and [3.15](physical-active-diag-transition-regression-py315.json) reports
are byte-identical (SHA-256
`9258a6955f3f3a0eec8baafa33758ef93369a32ce11fb9438134f41c66a29286`).
The [filtered analysis](physical-active-diag-filtered-after-urs-b-crlf-py39.json)
selects 21 high-plateau samples from 400–1,200 ms and 850–900 ADC codes;
its Python 3.9 and 3.15 reports are also byte-identical.

The comparison only aligns whole sample indices. It does not measure the
step time within a 40 ms interval, electrical latency, or target-rail voltage.
It leaves the exact-index regression unchanged and records both the failure
and the explicitly chosen alignment limits.
