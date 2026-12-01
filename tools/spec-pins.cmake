# The kbl-spec files the editor bundles in resources/schema/0.4/, byte for byte as the spec publishes them at
# KBL_SPEC_REF (a release tag, or a commit before the release). After replacing a copy, update its SHA-256 here:
#   cmake -DFETCH=ON -P tools/spec-copies.cmake    # downloads both at KBL_SPEC_REF and compares bytes
set(KBL_SPEC_REF "v0.4.4")
set(KBL_SPEC_FILES kbl.schema.json kbl.known-values.json)
set(KBL_SPEC_SHA256_kbl.schema.json "68c13613a96435a85757c0cbca2257f906c47218ae9c0ed703e423d73a0f4a56")
set(KBL_SPEC_SHA256_kbl.known-values.json "dde17f4a30006c45bfe862e5544e0e18b50a081e335e808170c26694ef6cc825")
