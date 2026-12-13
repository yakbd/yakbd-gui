# The yakbd-cli release the tests and local builds use. The release workflow ignores this and takes the latest
# tagged release, checked by its build provenance attestation (the Packages workflow, .github/workflows/release.yml).
set(YAKBD_CLI_TAG "v0.11.0")
set(YAKBD_CLI_SHA256SUMS_SHA256 "51fa9e2ae79430521ceb3691b2fbc6986908c97cfdd3334d78398b7b88388c12")
# A yakbd-cli commit that the Linux workflow builds and tests with instead of the release above, while the editor
# needs a CLI that is not released yet (empty: the release). Local builds pass -DYAKBD_CLI=<that build>.
set(YAKBD_CLI_COMMIT "dc64d919afefcc401a9e9f7a6da3c2fc5ee412d0")
