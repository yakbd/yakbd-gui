# The yakbd-cli release the tests and local builds use. The release workflow ignores this and takes the latest
# tagged release, checked by its build provenance attestation (the Packages workflow, .github/workflows/release.yml).
set(YAKBD_CLI_TAG "v0.12.0")
set(YAKBD_CLI_SHA256SUMS_SHA256 "7ad3f56bd6f8956a52098ddde6dc644faadaf20ecb16d96fdf46a49413792efe")
# A yakbd-cli commit that the Linux workflow builds and tests with instead of the release above, while the editor
# needs a CLI that is not released yet (empty: the release). Local builds pass -DYAKBD_CLI=<that build>.
set(YAKBD_CLI_COMMIT "")
