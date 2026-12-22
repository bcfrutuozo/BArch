Local kernel fixups: `kernel-update` applies every `*.patch` here after `prepare()` (BORE applied),
skips one that is already upstream and stops on one that no longer applies. Empty since 7.4.0
(2026-12-22): the xhci fix (upstream 6895dbdc19d9) shipped in it. See docs/machine.md.
