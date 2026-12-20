# The yakbd-cli release the tests and local builds use. The release workflow ignores this and takes the latest
# tagged release, checked by its build provenance attestation (the Packages workflow, .github/workflows/release.yml).
set(YAKBD_CLI_TAG "v0.13.0")
set(YAKBD_CLI_SHA256SUMS_SHA256 "ab09870e0e0b7d9f0b8ff7058620edd190213dba9cf04e84dc2d6a9134dd1232")
# A yakbd-cli commit that the Linux workflow builds and tests with instead of the release above, while the editor
# needs a CLI that is not released yet (empty: the release). Local builds pass -DYAKBD_CLI=<that build>.
set(YAKBD_CLI_COMMIT "")
