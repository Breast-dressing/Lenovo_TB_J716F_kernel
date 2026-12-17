# Q706F 4.19.312 + J716F patches test branch

This is a test branch, separate from the existing J716F 4.19.325 branches.

- CI fetches `ungeskriptet/android_kernel_lenovo_sm8250` at commit
  `50476ae7baf25dac0ca6be24acec79d71f49ff36` (`lineage-21`, kernel 4.19.312).
- It applies the 15 J716F kernel patches from
  `ci/q706f-4.19.312-patches/` in order.
- Target config: `vendor/kona-perf_defconfig`.
- Module signing is disabled for this test, matching the previous custom 4.19.325
  setup, so in-tree modules built with the Image can be loaded. `CONFIG_MODVERSIONS`
  remains enabled.
- The Q706F tree already contains the Goodix GT738X touch driver (no CTN730) and
  the old simple-`msi-parent` `of/irq.c` handling; both are needed by the J716F
  stock DTB.
- The workflow publishes `Image`, module archive and metadata to the
  `q706f-4.19.312-test` pre-release with the GitHub Actions token.

The boot image must be repacked separately with the stock J716F boot image
(kernel/DTP unchanged except `Image`), and the module overlay must be installed
on the device. Do not flash this test build over the existing 4.19.325 branches
without keeping their artifacts.
