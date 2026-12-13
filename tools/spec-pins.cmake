# The kbl-spec files the editor bundles in resources/schema/<version>/, byte for byte as the spec publishes them at
# KBL_SPEC_REF_<version> (a release tag, or a commit before the release). After replacing a copy, update its SHA-256
# here:
#   cmake -DFETCH=ON -P tools/spec-copies.cmake    # downloads every copy at its reference and compares bytes
set(KBL_SPEC_VERSIONS 0.12)
set(KBL_SPEC_FILES kbl.schema.json kbl.known-values.json)
set(KBL_SPEC_REF_0.12 "19175e411a70e1e423149f76b444fc074dd00641")
set(KBL_SPEC_SHA256_0.12_kbl.schema.json "55faf201c9a134fe780eb8d52ac76e60401494eda19aa14fd0c369a3fc231804")
set(KBL_SPEC_SHA256_0.12_kbl.known-values.json "0a25b969dbaa7c41f2cc9361e944b6a16682974d2cf402b72e90a8d4be144745")
