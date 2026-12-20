# The yakbd-cli release the tests and local builds use. The release workflow ignores this and takes the latest
# tagged release, checked by its build provenance attestation (the Packages workflow, .github/workflows/release.yml).
set(YAKBD_CLI_TAG "v0.12.2")
set(YAKBD_CLI_SHA256SUMS_SHA256 "99bc594bf68e3077c0a21f4c4db404b388a6184b146422c220d190398efeba23")
# A yakbd-cli commit that the Linux workflow builds and tests with instead of the release above, while the editor
# needs a CLI that is not released yet (empty: the release). Local builds pass -DYAKBD_CLI=<that build>.
set(YAKBD_CLI_COMMIT "c5ac0077ed1db29fc2d123b5ec3817fbc8651d94")
