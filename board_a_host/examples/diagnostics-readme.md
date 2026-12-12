# Diagnostic adapter examples

All example input and output in this `diagnostics-*` set is **simulated**. No electrical measurement was performed.

`adapters.board_a_adc(rawbytes, config)` consumes one exact `READ_ADC` export, retaining raw bytes/codes and deriving a V6-compatible voltage trace. Required configuration: `instrument_id`, `reference_v`, `voltage_u_v`, `classification`. Optional: `channel_name`, `timebase_id`, `acquisition_total`, `time_uncertainty_s`. Its return has `trace` and `metadata`; source provenance is retained while derived values are classified `calculated`.

`adapters.board_a_edges(rawbytes, config)` consumes exact `READ_EDGE` output and returns edge annotations, period/frequency statistics and explicit counter-resolution limitations. Required configuration: `instrument_id`, `classification`, `edge_polarity`. Optional: `timebase_id`, `acquisition_total`, `time_uncertainty_s`. Rising and falling selections are separate acquisitions; this export does not determine duty cycle.

`adapters.pico_timing(protocol.review(raw, classification))` compares relative Board B sampling-counter intervals with Pico line-processing intervals. It removes arbitrary clock origins and returns overlay data, residual statistics and an apparent relative-rate fit. This fit combines clock differences with transport buffering. Absolute latency and independently calibrated time accuracy are explicitly unavailable.

The optional whole-acquisition count must come from the matching acquisition/status record. A header completion flag alone does not establish that one 64-row-or-smaller exported slice contains the whole capture. The parser rejects duplicates, gaps, count mismatch, truncation and ambiguous timer unwrapping.

`adapters.trace_csv(trace)` exports a validated trace with spreadsheet-safe labels. The original byte export is retained separately in the adapter metadata.
