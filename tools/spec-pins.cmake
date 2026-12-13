# The kbl-spec files the editor bundles in resources/schema/<version>/, byte for byte as the spec publishes them at
# KBL_SPEC_REF_<version> (a release tag, or a commit before the release). After replacing a copy, update its SHA-256
# here:
#   cmake -DFETCH=ON -P tools/spec-copies.cmake    # downloads every copy at its reference and compares bytes
set(KBL_SPEC_VERSIONS 0.4 0.5 0.6 0.7 0.8)
set(KBL_SPEC_FILES kbl.schema.json kbl.known-values.json)
set(KBL_SPEC_REF_0.4 "v0.4.8")
set(KBL_SPEC_SHA256_0.4_kbl.schema.json "68c13613a96435a85757c0cbca2257f906c47218ae9c0ed703e423d73a0f4a56")
set(KBL_SPEC_SHA256_0.4_kbl.known-values.json "dde17f4a30006c45bfe862e5544e0e18b50a081e335e808170c26694ef6cc825")
set(KBL_SPEC_REF_0.5 "v0.5.1")
set(KBL_SPEC_SHA256_0.5_kbl.schema.json "97edb8cf0d1b5afa2bfcf705a6dfab37d98fea8fd7823c2ef6ee1f7c9694e734")
set(KBL_SPEC_SHA256_0.5_kbl.known-values.json "68cea6ddae59b80904a86dc5e6d36a674955d04fad5fd48b3d6127c957fcfaae")
set(KBL_SPEC_REF_0.6 "v0.6.0")
set(KBL_SPEC_SHA256_0.6_kbl.schema.json "09ca3d680f2b327af17a4a62455c6276ce16189d859fb9daaa8efcab181a7cc9")
set(KBL_SPEC_SHA256_0.6_kbl.known-values.json "fa9c4f64064db9d656ee223729a22457e2ff405faff3ffcd940266a838c412c5")
set(KBL_SPEC_REF_0.7 "v0.7.1")
set(KBL_SPEC_SHA256_0.7_kbl.schema.json "1a8e9c61fafa48b1b6a6505be31aed0c2bdbe2a0a8ef8d5cbaa2528d19267f5f")
set(KBL_SPEC_SHA256_0.7_kbl.known-values.json "efef0713c7b0992bff029284484eb8530a579fce5ff83bad17fa326d1f1364d0")
# 0.8: a kbl-spec main commit until the spec's v0.8.0 release
set(KBL_SPEC_REF_0.8 "d282f459a3533ee44b12192d2a364e5e8eb76274")
set(KBL_SPEC_SHA256_0.8_kbl.schema.json "ed369e1f27b100b926c2993ba64521729a114fdddbfcbcb133fb3439cf902616")
set(KBL_SPEC_SHA256_0.8_kbl.known-values.json "b8093b56187b6367198848aaf6ab9ad0ab5d4ef03e0dd7907b931dbb38f76e84")
