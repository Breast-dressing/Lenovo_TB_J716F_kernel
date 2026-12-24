# J716F 6.18.70 CI control branch

This orphan branch contains only CI control files.

- Target source branch: `j716f-6.18.70`
- Base commit for this run: `30f711bf2e86daf05e50e320990dbcbe4b144edd`
- External J716F hardware description:
  `windows0041/J716F-ubuntu` commit
  `59a38b00bbcad352ae6ea0db3163268551f17a5f`,
  path `kernel/linux-7.4-rc2/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts`
- That file is verified by SHA-256 before use:
  `df6f60dd53212cee3374c285148a0259b35ec0a1d08a5133185dea06f189cca6`

Editing `ci/patches/*`, `ci/job.sh` or `ci/setup.sh` does not trigger the
workflow. Change `ci/trigger` after uploading a new patch set. A failed
build publishes its tail log to the `ci-report-j716f` branch.
