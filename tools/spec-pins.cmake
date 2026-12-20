# The kbl-spec files the editor bundles in resources/schema/<version>/, byte for byte as the spec publishes them at
# KBL_SPEC_REF_<version> (a release tag, or a commit before the release). After replacing a copy, update its SHA-256
# here:
#   cmake -DFETCH=ON -P tools/spec-copies.cmake    # downloads every copy at its reference and compares bytes
set(KBL_SPEC_VERSIONS 0.12 0.13)
set(KBL_SPEC_FILES kbl.schema.json kbl.known-values.json)
set(KBL_SPEC_REF_0.12 "v0.12.1")
set(KBL_SPEC_SHA256_0.12_kbl.schema.json "5449ee33ee0a515c117948fe1602293847d6457877f7799ba0246b7cb1725cdf")
set(KBL_SPEC_SHA256_0.12_kbl.known-values.json "0a25b969dbaa7c41f2cc9361e944b6a16682974d2cf402b72e90a8d4be144745")
set(KBL_SPEC_REF_0.13 "27166a4e4a4f90c875c88345eac7e7a0ab053708")
set(KBL_SPEC_SHA256_0.13_kbl.schema.json "b4f6d70fe139109106866b6326b4e45dd0e3ac02c0c343b218c84745e77834ca")
set(KBL_SPEC_SHA256_0.13_kbl.known-values.json "f2c6e2e2d9f7542821799b5883f48ff2f72ca3dffd53482d8cdd6a4c3419c6a9")
