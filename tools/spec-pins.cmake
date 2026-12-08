# The kbl-spec files the editor bundles in resources/schema/<version>/, byte for byte as the spec publishes them at
# KBL_SPEC_REF_<version> (a release tag, or a commit before the release). After replacing a copy, update its SHA-256
# here:
#   cmake -DFETCH=ON -P tools/spec-copies.cmake    # downloads every copy at its reference and compares bytes
set(KBL_SPEC_VERSIONS 0.4 0.5)
set(KBL_SPEC_FILES kbl.schema.json kbl.known-values.json)
set(KBL_SPEC_REF_0.4 "v0.4.8")
set(KBL_SPEC_SHA256_0.4_kbl.schema.json "68c13613a96435a85757c0cbca2257f906c47218ae9c0ed703e423d73a0f4a56")
set(KBL_SPEC_SHA256_0.4_kbl.known-values.json "dde17f4a30006c45bfe862e5544e0e18b50a081e335e808170c26694ef6cc825")
# kbl-spec main before the v0.5.0 release; re-pin to the tag when it exists.
set(KBL_SPEC_REF_0.5 "1d28ea4bd4db6f906a9e2006f7342701a6a2876d")
set(KBL_SPEC_SHA256_0.5_kbl.schema.json "97edb8cf0d1b5afa2bfcf705a6dfab37d98fea8fd7823c2ef6ee1f7c9694e734")
set(KBL_SPEC_SHA256_0.5_kbl.known-values.json "68cea6ddae59b80904a86dc5e6d36a674955d04fad5fd48b3d6127c957fcfaae")
