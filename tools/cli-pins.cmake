# The yakbd-cli release the tests and local builds use. The release workflow ignores this and takes the latest
# tagged release, checked by its build provenance attestation (the Packages workflow, .github/workflows/release.yml).
set(YAKBD_CLI_TAG "v0.12.1")
set(YAKBD_CLI_SHA256SUMS_SHA256 "2a331047ed5d526d57dde339d19372be8f852ae8f66db6e52833663586078fe8")
# A yakbd-cli commit that the Linux workflow builds and tests with instead of the release above, while the editor
# needs a CLI that is not released yet (empty: the release). Local builds pass -DYAKBD_CLI=<that build>.
set(YAKBD_CLI_COMMIT "")
